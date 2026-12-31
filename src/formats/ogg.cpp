// SPDX-License-Identifier: Apache-2.0
#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "formats/formatreader.h"
#include "tagforms/vorbiscomment.h"

namespace tagcomp {

namespace {

// The capture pattern, the version, flags, the granule position, the serial number of the stream, the number of the page, a
// checksum and the number of segments.
constexpr std::string_view CAPTURE_PATTERN = "OggS";
constexpr std::size_t PAGE_HEADER_SIZE = 27;
constexpr std::size_t CHECKSUM_OFFSET = 22;

// Pages looked at from the start, and how many bytes of Options::maxTagSize allow for one more. Some writers put 4 KiB into a page and
// others 64, so only a file of nearly empty ones has more.
constexpr std::uint64_t MIN_HEAD_PAGES = 64;
constexpr std::uint64_t HEAD_SIZE_PER_PAGE = 1024;

// How much of the end of a file is searched for its last pages. That is more than the largest page, so the last one is
// always whole in it.
constexpr std::uint64_t TAIL_SIZE = 96 * 1024;

// How much of the tail is run through a checksum in all. The pages in it need its size once; what goes beyond that are bytes
// which only look like pages, and a file can be made of those.
constexpr std::size_t MAX_CHECKED_SIZE = 32 * TAIL_SIZE;

/// A page without its body.
struct Page {
  bool continued = false;    ///< its first packet began on an earlier page
  bool beginsStream = false;
  std::int64_t granule = -1; ///< the position of the stream at the end of the page, in units of its codec
  std::uint32_t serial = 0;
  Bytes lacing;              ///< the sizes of the segments, which make the packets

  std::size_t headerSize() const { return PAGE_HEADER_SIZE + lacing.size(); }

  std::size_t bodySize() const
  {
    std::size_t size = 0;
    for(const std::uint8_t segment : lacing)
      size += segment;
    return size;
  }
};

bool startsPage(ByteView bytes)
{
  return bytes.has(0, PAGE_HEADER_SIZE) && bytes.contains(CAPTURE_PATTERN) && bytes[4] == 0;
}

/// The page with the header \p header, which startsPage() is true for, and the segments \p lacing.
Page parsePage(ByteView header, ByteView lacing)
{
  Page page;
  page.continued = header[5] & 0x01;
  page.beginsStream = header[5] & 0x02;
  page.granule = static_cast<std::int64_t>(header.le64(6));
  page.serial = header.le32(14);
  page.lacing.assign(lacing.begin(), lacing.end());
  return page;
}

/// What a byte adds to a CRC-32 with the polynomial 0x04C11DB7 and without reflection: in the first table on its own, and in the
/// ones after it with one to seven more bytes behind it.
constexpr std::array<std::array<std::uint32_t, 256>, 8> CHECKSUMS = [] {
  std::array<std::array<std::uint32_t, 256>, 8> tables {};
  for(std::uint32_t i = 0; i < 256; ++i) {
    std::uint32_t value = i << 24;
    for(std::size_t behind = 0; behind < tables.size(); ++behind) {
      for(int bit = 0; bit < 8; ++bit)
        value = value & 0x80000000 ? value << 1 ^ 0x04C11DB7 : value << 1;
      tables[behind][i] = value;
    }
  }
  return tables;
}();

/// The checksum of what has the checksum \p sum with \p bytes behind it.
std::uint32_t addToChecksum(std::uint32_t sum, ByteView bytes)
{
  // Eight bytes at once: none of them has to wait for the sum of those before it, which takes most of the time one by one.
  for(; bytes.has(0, 8); bytes = bytes.sub(8)) {
    sum ^= bytes.be32(0);
    sum = CHECKSUMS[7][sum >> 24] ^ CHECKSUMS[6][sum >> 16 & 0xFF] ^ CHECKSUMS[5][sum >> 8 & 0xFF] ^ CHECKSUMS[4][sum & 0xFF] ^
          CHECKSUMS[3][bytes[4]] ^ CHECKSUMS[2][bytes[5]] ^ CHECKSUMS[1][bytes[6]] ^ CHECKSUMS[0][bytes[7]];
  }
  for(const std::uint8_t byte : bytes)
    sum = sum << 8 ^ CHECKSUMS[0][sum >> 24 ^ byte];
  return sum;
}

/// The checksum of a page, in which the one it states counts as zero.
std::uint32_t checksumOf(ByteView page)
{
  constexpr std::array<std::uint8_t, 4> ZEROS {};
  const std::uint32_t start = addToChecksum(0, page.sub(0, CHECKSUM_OFFSET));
  return addToChecksum(addToChecksum(start, {ZEROS.data(), ZEROS.size()}), page.sub(CHECKSUM_OFFSET + ZEROS.size()));
}

/// What the first packet of a stream says about it: where its Vorbis comment is in the second one, and how its granule
/// positions count time.
struct Codec {
  bool isVideo = false;
  /// Where the comment starts in the packet, or nothing if that is not a comment header.
  std::function<std::optional<std::size_t>(ByteView packet)> commentOffset;
  /// The length in milliseconds of a stream that ends at a granule position.
  std::function<double(std::int64_t granule)> milliseconds;
};

/// A comment header that starts with \p prefix.
std::function<std::optional<std::size_t>(ByteView)> after(std::string_view prefix)
{
  return [prefix](ByteView packet) { return packet.contains(prefix) ? std::optional<std::size_t>(prefix.size()) : std::nullopt; };
}

/// Audio whose granule positions count samples, \p preSkip of which are not played.
std::function<double(std::int64_t)> samples(double sampleRate, std::int64_t preSkip = 0)
{
  return [=](std::int64_t granule) { return sampleRate > 0 ? static_cast<double>(granule - preSkip) * 1000.0 / sampleRate : 0; };
}

std::optional<Codec> identify(ByteView packet)
{
  using namespace std::literals;
  if(packet.contains("\x80theora"sv) && packet.has(0, 42)) {
    // A granule position is the number of the last keyframe, shifted, and the number of frames since. Before version 3.2.1
    // the frames were counted from zero.
    const double rate = packet.be32(22);
    const double base = packet.be32(26);
    const int shift = (packet[40] & 0x03) << 3 | packet[41] >> 5;
    const int first = packet.be(7, 3) < 0x030201 ? 1 : 0;
    return Codec {true, after("\x81theora"sv), [=](std::int64_t granule) {
      const std::int64_t frames = (granule >> shift) + (granule & ((std::int64_t {1} << shift) - 1)) + first;
      return rate > 0 && base > 0 ? static_cast<double>(frames) * 1000.0 * base / rate : 0;
    }};
  }
  if(packet.contains("\x01vorbis"sv) && packet.has(0, 16))
    return Codec {false, after("\x03vorbis"sv), samples(packet.le32(12))};
  if(packet.contains("OpusHead"sv) && packet.has(0, 12))
    return Codec {false, after("OpusTags"sv), samples(48000, packet.le16(10))};
  if(packet.contains("\x7F" "FLAC"sv) && packet.has(0, 30)) {
    // The second packet is a metadata block: a type, of which 4 is a Vorbis comment, and a size.
    const auto comment = [](ByteView block) { return (block[0] & 0x7F) == 4 ? std::optional<std::size_t>(4) : std::nullopt; };
    return Codec {false, comment, samples(static_cast<double>(packet.be(27, 3) >> 4))};
  }
  if(packet.contains("Speex   "sv) && packet.has(0, 40))
    return Codec {false, after(""sv), samples(packet.le32(36))};
  // Ogg Media, by the filters that brought any codec of Windows into Ogg: a type, the kind of the stream in 8 bytes, its codec, the
  // size of this header, the time per unit in units of 100 ns and the samples per unit.
  if(packet.has(0, 33) && (packet.contains("\x01video"sv) || packet.contains("\x01" "audio"sv))) {
    const bool isVideo = packet.contains("\x01video"sv);
    const auto time = static_cast<double>(packet.le64(17));
    const auto perUnit = static_cast<double>(packet.le64(25));
    // The granule position of video is the number of the last picture, counted from zero, and that is shown for a unit as well.
    const int last = isVideo ? 1 : 0;
    return Codec {isVideo, after("\x03vorbis"sv), [=](std::int64_t granule) {
      return perUnit > 0 ? static_cast<double>(granule + last) * time / perUnit / 10000.0 : 0;
    }};
  }
  return std::nullopt;
}

/// The first two packets of a stream, put together from the segments of its pages.
class Stream {
public:
  std::optional<Codec> codec;
  std::optional<Bytes> comment;

  /// Whether nothing more of the stream is needed.
  bool isDone() const { return done_; }

  /// Takes the segments of \p page from \p body, its body or the start of that.
  void take(const Page &page, ByteView body)
  {
    // The rest of a packet whose beginning was not seen is no packet, and one that is not continued has been cut off.
    bool skipping = page.continued && !unfinished_;
    if(!page.continued)
      packet_.clear();
    std::size_t start = 0;
    std::size_t end = 0;
    const auto takePart = [&] {
      const ByteView part = body.sub(start, end - start);
      packet_.insert(packet_.end(), part.begin(), part.end());
    };
    for(const std::uint8_t segment : page.lacing) {
      end += segment;
      // A segment of less than 255 bytes ends its packet.
      if(segment == 255)
        continue;
      if(!skipping) {
        takePart();
        finishPacket();
      }
      packet_.clear();
      if(done_)
        return;
      skipping = false;
      start = end;
    }
    if(!skipping)
      takePart();
    // One that is skipped is not taken up on the next page either.
    unfinished_ = !skipping && !page.lacing.empty() && page.lacing.back() == 255;
  }

  /// Makes do with what there is of the comment, when no more pages are read. Fields that are not whole are left out later.
  void end()
  {
    if(codec && !done_)
      finishPacket();
  }

private:
  void finishPacket()
  {
    if(!codec) {
      codec = identify(packet_);
      done_ = !codec;
      return;
    }
    comment = std::move(packet_);
    done_ = true;
  }

  Bytes packet_;
  // Whether the packet goes on on the next page.
  bool unfinished_ = false;
  bool done_ = false;
};

/// Ogg, with video of Theora or Ogg Media and the audio codecs that go with it.
///
/// The pages of several streams alternate in a file. Every stream begins with a packet that names its codec and one with a
/// Vorbis comment, and the first pages of all streams come before anything else. How long a stream is, is said by the position
/// on its last page, at the end of the file.
///
/// Nothing states the size of a comment, which can have pictures. So a part of the file from its start on is read, Options::maxTagSize,
/// and what is not in it is left out.
class OggReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    if(!readHead())
      return false;
    // A muxer that tags one stream tags the video, so its comment comes first.
    std::stable_sort(order_.begin(), order_.end(), [this](std::uint32_t a, std::uint32_t b) { return isVideo(a) && !isVideo(b); });
    int index = 0;
    for(const std::uint32_t serial : order_) {
      const Stream &stream = streams_.at(serial);
      const auto offset = stream.comment ? stream.codec->commentOffset(*stream.comment) : std::nullopt;
      if(!offset)
        continue;
      TagBlock block(tags_, TagForm::VorbisComment, index++);
      readVorbisComment(ByteView(*stream.comment).sub(*offset), block, pictures_);
    }
    // Any stream could be the longest.
    if(allBegun_)
      readLength();
    return true;
  }

private:
  bool isVideo(std::uint32_t serial) const
  {
    const auto &codec = streams_.at(serial).codec;
    return codec && codec->isVideo;
  }

  /// Reads the pages at the start, until every stream has given its comment or Options::maxTagSize is reached.
  bool readHead()
  {
    const std::uint64_t end = std::min<std::uint64_t>(in_.size(), in_.maxTagSize());
    const std::uint64_t pages = MIN_HEAD_PAGES + end / HEAD_SIZE_PER_PAGE;
    std::uint64_t position = 0;
    // The first page shows that this is an Ogg file.
    for(std::uint64_t i = 0; i < pages && (i == 0 || position < end); ++i) {
      const auto header = in_.read(position, PAGE_HEADER_SIZE);
      if(!header || !startsPage(*header))
        break;
      const auto lacing = in_.read(position + PAGE_HEADER_SIZE, header->back());
      if(!lacing)
        break;
      const Page page = parsePage(*header, *lacing);
      if(!page.beginsStream)
        allBegun_ = true;
      else if(!allBegun_ && streams_.emplace(page.serial, Stream()).second)
        order_.push_back(page.serial);
      position += page.headerSize();
      const auto stream = streams_.find(page.serial);
      if(stream != streams_.end() && !stream->second.isDone()) {
        const std::uint64_t size = std::min<std::uint64_t>(page.bodySize(), end - std::min(end, position));
        const auto body = in_.read(position, static_cast<std::size_t>(size));
        if(!body)
          break;
        stream->second.take(page, *body);
      }
      position += page.bodySize();
      if(allBegun_ && std::all_of(streams_.begin(), streams_.end(), [](const auto &entry) { return entry.second.isDone(); }))
        break;
    }
    for(auto &[serial, stream] : streams_)
      stream.end();
    return !streams_.empty();
  }

  /// Finds the last page of each stream and takes the length of the longest.
  void readLength()
  {
    const std::uint64_t start = in_.size() - std::min(in_.size(), TAIL_SIZE);
    const auto bytes = in_.read(start, static_cast<std::size_t>(in_.size() - start));
    if(!bytes)
      return;
    const ByteView tail(*bytes);
    const std::string_view chars = tail.chars();
    std::map<std::uint32_t, std::int64_t> granules;
    std::size_t checked = 0;
    std::size_t next = 0;
    for(std::size_t position = chars.find(CAPTURE_PATTERN); position != std::string_view::npos; position = chars.find(CAPTURE_PATTERN, next)) {
      // The tail can start anywhere in a page, and the pattern of a page can occur in the media, so a page only counts if
      // its checksum is right.
      next = position + 1;
      const ByteView rest = tail.sub(position);
      if(!startsPage(rest) || !rest.has(PAGE_HEADER_SIZE, rest[PAGE_HEADER_SIZE - 1]))
        continue;
      const Page page = parsePage(rest, rest.sub(PAGE_HEADER_SIZE, rest[PAGE_HEADER_SIZE - 1]));
      const std::size_t size = page.headerSize() + page.bodySize();
      if(!rest.has(0, size))
        continue;
      checked += size;
      if(checked > MAX_CHECKED_SIZE)
        return;
      if(checksumOf(rest.sub(0, size)) != rest.le32(CHECKSUM_OFFSET))
        continue;
      // A stream that did not begin at the start belongs to another file chained to this one. The positions of its pages do
      // not include what came before, so no page tells the length of the whole.
      if(streams_.count(page.serial) == 0)
        return;
      if(page.granule >= 0)
        granules[page.serial] = page.granule;
      next = position + size;
    }
    double longest = 0;
    for(const auto &[serial, granule] : granules) {
      if(const auto &codec = streams_.at(serial).codec)
        longest = std::max(longest, codec->milliseconds(granule));
    }
    setDuration(longest);
  }

  std::map<std::uint32_t, Stream> streams_;
  // The streams in the order they begin.
  std::vector<std::uint32_t> order_;
  // Whether the pages that begin a stream have all been seen.
  bool allBegun_ = false;
};

}  // namespace

std::unique_ptr<FormatReader> makeOggReader(Reader &in)
{
  return std::make_unique<OggReader>(in);
}

}  // namespace tagcomp
