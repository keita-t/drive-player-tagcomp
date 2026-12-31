// SPDX-License-Identifier: Apache-2.0
#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/text.h"
#include "formats/formatreader.h"
#include "formats/midi.h"
#include "tagforms/id3v2.h"

namespace tagcomp {

namespace {

using namespace std::literals;

// A name of four characters and a 32-bit little-endian size.
constexpr std::size_t HEADER_SIZE = 8;

// What a writer that could not go back and fill the size in has left in its place.
constexpr std::uint32_t UNKNOWN_SIZE = 0xFFFFFFFF;

// Chunks looked at; writers put fewer than a dozen into a file.
constexpr std::size_t MAX_CHUNKS = 64;

// The first chunk inside the RIFF chunk, after the header of that and the form type.
constexpr std::uint64_t FIRST_CHUNK = 12;

/// The names of Wave64, which are GUIDs. Most of them start with a name of RIFF in small letters and go on with the same bytes.
namespace wave64 {
  constexpr std::size_t NAME_SIZE = 16;
  constexpr std::string_view RIFF = "riff\x2E\x91\xCF\x11\xA5\xD6\x28\xDB\x04\xC1\x00\x00"sv;
  constexpr std::string_view LIST = "list\x2F\x91\xCF\x11\xA5\xD6\x28\xDB\x04\xC1\x00\x00"sv;
  constexpr std::string_view WAVE = "wave\xF3\xAC\xD3\x11\x8C\xD1\x00\xC0\x4F\x8E\xDB\x8A"sv;
  constexpr std::string_view SUMMARY_LIST = "\xBC\x94\x5F\x92\x5A\x52\xD2\x11\x86\xDC\x00\xC0\x4F\x8E\xDB\x8A"sv;

  // A name and a 64-bit size, which counts these as well.
  constexpr std::uint64_t HEADER_SIZE = NAME_SIZE + 8;
  // The first chunk behind the header of the file and the form type, which is a GUID too.
  constexpr std::uint64_t FIRST_CHUNK = HEADER_SIZE + NAME_SIZE;
  constexpr std::uint64_t ALIGNMENT = 8;
}

constexpr CodedName INFO_FIELDS[] = {
  {"INAM", "TITLE"},
  {"IART", "ARTIST"},
  {"IPRD", "ALBUM"},
  {"IGNR", "GENRE"},
  {"ICRD", "DATE"},
  {"ITRK", "TRACKNUMBER"},
  {"IPRT", "TRACKNUMBER", 1},
  {"ICMT", "COMMENT"},
  {"ICOP", "COPYRIGHT"},
  {"IMUS", "COMPOSER"},
  {"IWRI", "LYRICIST"},
  {"IENG", "ENGINEER"},
  {"IPUB", "LABEL"},
  {"ISFT", "ENCODING"},
  {"ITCH", "ENCODEDBY"},
  {"ILNG", "LANGUAGE"},
  {"IMED", "MEDIA"},
  {"IBPM", "BPM"},
  {"ISRC", "ISRC"},
};

/// The four printable characters at \p offset, or an empty string if they are not.
std::string_view nameAt(ByteView bytes, std::size_t offset)
{
  const ByteView name = bytes.sub(offset, 4);
  const bool printable = std::all_of(name.begin(), name.end(), [](std::uint8_t c) { return c >= 0x20 && c <= 0x7E; });
  return name.size() == 4 && printable ? name.chars() : std::string_view();
}

/// What the chunk of Wave64 with the GUID \p name is called in RIFF, or \p name itself if RIFF has no such chunk.
std::string_view riffName(ByteView name)
{
  if(name.contains(wave64::LIST))
    return "LIST";
  return name.contains(wave64::WAVE.substr(4), 4) && !nameAt(name, 0).empty() ? nameAt(name, 0) : name.chars();
}

/// A chunk of the file. The size it states can be more than the file has.
struct Chunk {
  std::string name;
  std::uint64_t dataStart = 0;
  std::uint64_t size = 0;
};

/// A chunk inside a list that was read whole.
struct Child {
  std::string_view name;
  ByteView data;

  /// The type of a list, which its data start with.
  std::string_view listType() const { return name == "LIST" ? nameAt(data, 0) : std::string_view(); }
};

/// Adds the fields of a list whose names are those of INFO.
class FieldList {
public:
  FieldList(FoundTags &tags, TagForm form, int block) : block_(tags, form, block) {}

  void add(std::string_view name, std::string_view text)
  {
    const std::string value = trimmed(text);
    // The first of several fields with the same name counts.
    if(!value.empty() && seen_.insert(std::string(name)).second)
      block_.add(knownName(INFO_FIELDS, name), name, value);
  }

private:
  TagBlock block_;
  std::set<std::string> seen_;
};

/// Where the chunk after one of \p size bytes that ends at \p end starts. A chunk of odd size is followed by a zero;
/// if the byte there is not zero, the writer has left it out and the next chunk starts at once. This holds for the
/// chunks of the file and for those in a list.
template <typename Position>
Position afterPadding(Position end, std::uint64_t size, bool followedByZero)
{
  return size % 2 != 0 && followedByZero ? end + 1 : end;
}

/// The chunks in \p list, which starts with the type of the list, up to the first that is malformed or does not fit.
std::vector<Child> childrenOf(ByteView list)
{
  std::vector<Child> children;
  std::size_t position = 4;
  while(list.has(position, HEADER_SIZE)) {
    const std::string_view name = nameAt(list, position);
    const std::size_t size = list.le32(position + 4);
    position += HEADER_SIZE;
    if(name.empty() || !list.has(position, size))
      break;
    children.push_back({name, list.sub(position, size)});
    position = afterPadding(position + size, size, list.has(position + size, 1) && list[position + size] == 0);
  }
  return children;
}

/// WAV, with its long forms RF64, BW64 and Wave64, AVI, and MIDI files in RIFF.
///
/// All are one RIFF chunk with a flat list of chunks in it. The reader walks the list by the headers of the
/// chunks, past the audio or video, and reads the ones that hold metadata wherever they are.
class RiffReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    const auto header = in_.read(0, FIRST_CHUNK);
    if(!header)
      return false;
    const ByteView bytes(*header);
    if(bytes.contains(wave64::RIFF.substr(0, FIRST_CHUNK)))
      return readWave64();
    const std::string_view magic = nameAt(bytes, 0);
    const std::string_view form = nameAt(bytes, 8);
    if(form == "WAVE" && (magic == "RIFF" || magic == "RF64" || magic == "BW64")) {
      walk(in_.size(), magic != "RIFF");
      // BW64 has nothing there but a dummy, which is to be ignored (ITU-R BS.2088).
      if(magic == "BW64")
        longSampleCount_ = 0;
      readWave();
      return true;
    }
    if(form == "RMID" && magic == "RIFF") {
      readRiffMidi();
      return true;
    }
    if(form == "AVI " && magic == "RIFF") {
      readAvi(bytes.le32(4));
      return true;
    }
    return false;
  }

private:
  /// The chunks up to \p end. The walk stops where no chunk header is and after a chunk that ends at or behind \p end.
  /// In a \p longForm, a chunk of its own holds the size of a data chunk that is too large for its header.
  void walk(std::uint64_t end, bool longForm)
  {
    std::uint64_t position = FIRST_CHUNK;
    while(chunks_.size() < MAX_CHUNKS && position <= end && end - position >= HEADER_SIZE) {
      const auto header = in_.read(position, HEADER_SIZE);
      if(!header || nameAt(*header, 0).empty())
        return;
      const std::uint32_t stated = ByteView(*header).le32(4);
      Chunk chunk {std::string(nameAt(*header, 0)), position + HEADER_SIZE, stated};
      if(longForm && chunk.name == "ds64" && !longDataSize_) {
        // The size of the file, the size of the data and the number of samples. The chunk comes before the data.
        if(const auto sizes = stated >= 16 ? in_.read(chunk.dataStart, std::min<std::size_t>(stated, 24)) : std::nullopt) {
          longDataSize_ = ByteView(*sizes).le64(8);
          longSampleCount_ = ByteView(*sizes).le64(16);
        }
      }
      if(chunk.name == "data" && stated == UNKNOWN_SIZE && longDataSize_)
        chunk.size = *longDataSize_;
      const std::uint64_t dataEnd = saturatingAdd(chunk.dataStart, chunk.size);
      chunks_.push_back(chunk);
      if(dataEnd >= end)
        return;
      const auto next = chunk.size % 2 != 0 ? in_.read(dataEnd, 1) : std::nullopt;
      position = afterPadding(dataEnd, chunk.size, next && next->front() == 0);
    }
  }

  /// The chunks of Wave64. Each starts at a multiple of 8 bytes.
  void walkWave64()
  {
    std::uint64_t position = wave64::FIRST_CHUNK;
    while(chunks_.size() < MAX_CHUNKS && in_.contains(position, wave64::HEADER_SIZE)) {
      const auto header = in_.read(position, wave64::HEADER_SIZE);
      if(!header)
        return;
      const ByteView bytes(*header);
      const std::uint64_t stated = bytes.le64(wave64::NAME_SIZE);
      Chunk chunk {std::string(riffName(bytes.sub(0, wave64::NAME_SIZE))), position + wave64::HEADER_SIZE, 0};
      if(stated < wave64::HEADER_SIZE) {
        // No chunk is that small. The audio is, when its writer could not go back and fill the size in.
        if(chunk.name == "data") {
          chunk.size = in_.size() - chunk.dataStart;
          chunks_.push_back(chunk);
        }
        return;
      }
      chunk.size = stated - wave64::HEADER_SIZE;
      chunks_.push_back(chunk);
      const std::uint64_t end = saturatingAdd(position, stated);
      position = saturatingAdd(end, (wave64::ALIGNMENT - end % wave64::ALIGNMENT) % wave64::ALIGNMENT);
    }
  }

  const Chunk *find(std::string_view name) const
  {
    const auto found = std::find_if(chunks_.begin(), chunks_.end(), [name](const Chunk &chunk) { return chunk.name == name; });
    return found == chunks_.end() ? nullptr : &*found;
  }

  std::optional<Bytes> dataOf(const Chunk *chunk) { return chunk ? in_.readText(chunk->dataStart, chunk->size) : std::nullopt; }

  /// The first list of \p type. A list can be the video itself, so only its type is read to find out.
  std::optional<Bytes> list(std::string_view type)
  {
    for(const Chunk &chunk : chunks_) {
      if(chunk.name != "LIST")
        continue;
      if(const auto stated = in_.read(chunk.dataStart, 4); stated && nameAt(*stated, 0) == type)
        return dataOf(&chunk);
    }
    return std::nullopt;
  }

  /// The INFO list. It does not tell the encoding of its strings: the specification says ASCII, writers use UTF-8 or
  /// a code page of Windows.
  void readInfo(int block)
  {
    const auto info = list("INFO");
    if(!info)
      return;
    FieldList fields(tags_, TagForm::RiffInfo, block);
    for(const Child &field : childrenOf(*info))
      fields.add(field.name, fromUtf8OrLatin1(field.data));
  }

  bool readWave64()
  {
    const auto header = in_.read(0, wave64::FIRST_CHUNK);
    if(!header || !ByteView(*header).contains(wave64::RIFF) || !ByteView(*header).contains(wave64::WAVE, wave64::HEADER_SIZE))
      return false;
    isWave64_ = true;
    walkWave64();
    readWave();
    readSummary(2);
    return true;
  }

  /// The summary of a Wave64 file, which has the fields of INFO in a list of its own: how many there are, and for each its name, the
  /// size of its text and the text in UTF-16.
  void readSummary(int block)
  {
    const auto summary = dataOf(find(wave64::SUMMARY_LIST));
    if(!summary)
      return;
    const ByteView bytes(*summary);
    FieldList fields(tags_, TagForm::Wave64Summary, block);
    std::size_t position = 4;
    for(std::uint32_t left = bytes.le32(0); left > 0 && bytes.has(position, HEADER_SIZE); --left) {
      const std::string_view name = nameAt(bytes, position);
      const std::size_t size = bytes.le32(position + 4);
      position += HEADER_SIZE;
      if(name.empty() || !bytes.has(position, size))
        break;
      fields.add(name, fromUtf16Le(bytes.sub(position, size)));
      position += size;
    }
  }

  /// A Standard MIDI File in a chunk. What INFO says is about the file, while the name of the first track is often just that.
  void readRiffMidi()
  {
    walk(in_.size(), false);
    readInfo(0);
    if(const Chunk *data = find("data"); data && data->dataStart <= in_.size()) {
      TagBlock block(tags_, TagForm::MidiEvents, 1);
      const std::uint64_t end = std::min(saturatingAdd(data->dataStart, data->size), in_.size());
      setDuration(readMidi(in_, data->dataStart, end, block).value_or(0));
    }
  }

  /// What the chunks of a WAV file say, whichever of its forms that has.
  void readWave()
  {
    readWaveDuration();
    // The ID3v2 tag says more than INFO, so its values come first.
    readInfo(1);
    const Chunk *id3 = find("id3 ");
    if(!id3)
      id3 = find("ID3 ");
    if(id3 && in_.contains(id3->dataStart, id3->size)) {
      TagBlock block(tags_, TagForm::Id3v2);
      id3v2::read(in_, id3->dataStart, id3->size, block, pictures_);
    }
  }

  /// The number of samples according to the data of a fact chunk, or 0 if they do not tell. It has 64 bits in Wave64 and 32 elsewhere. If
  /// it does not fit into those, RF64 has it with the size of the data.
  std::uint64_t samplesIn(ByteView fact) const
  {
    if(isWave64_ && fact.has(0, 8))
      return fact.le64(0);
    return fact.le32(0) == UNKNOWN_SIZE && longDataSize_ ? longSampleCount_ : fact.le32(0);
  }

  void readWaveDuration()
  {
    const auto bytes = dataOf(find("fmt "));
    if(!bytes || bytes->size() < 16)
      return;
    const ByteView format(*bytes);
    constexpr unsigned PCM = 1;
    constexpr unsigned IEEE_FLOAT = 3;
    constexpr unsigned EXTENSIBLE = 0xFFFE;
    // An extensible format names the real one in the first two bytes of a GUID.
    const unsigned tag = format.le16(0) == EXTENSIBLE && format.has(24, 2) ? format.le16(24) : format.le16(0);
    const std::uint32_t sampleRate = format.le32(4);
    const std::uint32_t byteRate = format.le32(8);
    if(tag != PCM && tag != IEEE_FLOAT && sampleRate > 0) {
      // The byte rate of a compressed format is an average. The number of samples is exact, if it is there.
      const Chunk *chunk = find("fact");
      const auto fact = dataOf(chunk);
      if(const std::uint64_t samples = fact ? samplesIn(*fact) : 0; samples > 0) {
        setDuration(static_cast<double>(samples) * 1000.0 / sampleRate);
        return;
      }
      // It is there, but the source did not give it.
      if(chunk && !fact && !in_.isComplete())
        return;
    }
    if(const Chunk *data = find("data"); data && byteRate > 0) {
      // A file that was cut short, or whose size was never filled in, plays what it has.
      const std::uint64_t size = std::min(data->size, in_.size() - std::min(in_.size(), data->dataStart));
      setDuration(static_cast<double>(size) * 1000.0 / byteRate);
    }
  }

  void readAvi(std::uint32_t statedSize)
  {
    // An OpenDML file goes on in further RIFF chunks, which only hold more video.
    const std::uint64_t statedEnd = std::uint64_t {8} + statedSize;
    walk(statedSize < 4 || statedEnd > in_.size() ? in_.size() : statedEnd, false);
    if(const auto header = list("hdrl"))
      readAviDuration(*header);
    readInfo(0);
  }

  void readAviDuration(ByteView header)
  {
    const auto children = childrenOf(header);
    ByteView mainHeader;
    std::optional<std::uint32_t> frames;
    for(const Child &child : children) {
      if(child.name == "avih" && mainHeader.empty())
        mainHeader = child.data;
      else if(child.listType() == "strl") {
        // The first video stream tells its length in units of its own.
        for(const Child &part : childrenOf(child.data)) {
          if(part.name != "strh" || nameAt(part.data, 0) != "vids")
            continue;
          const std::uint32_t scale = part.data.le32(20);
          const std::uint32_t rate = part.data.le32(24);
          const std::uint32_t length = part.data.le32(32);
          if(scale > 0 && rate > 0 && length > 0) {
            setDuration(static_cast<double>(length) * scale * 1000.0 / rate);
            return;
          }
        }
      }
      else if(child.listType() == "odml") {
        // The main header only counts the frames of the first RIFF chunk, this one those of all.
        for(const Child &part : childrenOf(child.data)) {
          if(part.name == "dmlh" && part.data.has(0, 4))
            frames = part.data.le32(0);
        }
      }
    }
    if(mainHeader.has(16, 4))
      setDuration(static_cast<double>(frames.value_or(mainHeader.le32(16))) * mainHeader.le32(0) / 1000.0);
  }

  std::vector<Chunk> chunks_;
  std::optional<std::uint64_t> longDataSize_;
  std::uint64_t longSampleCount_ = 0;
  bool isWave64_ = false;
};

}  // namespace

std::unique_ptr<FormatReader> makeRiffReader(Reader &in)
{
  return std::make_unique<RiffReader>(in);
}

}  // namespace tagcomp
