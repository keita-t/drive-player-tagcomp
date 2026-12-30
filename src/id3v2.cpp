// SPDX-License-Identifier: LGPL-2.1-only
#include "id3v2.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "names.h"
#include "text.h"

namespace tagcomp::id3v2 {

namespace {

constexpr std::size_t FOOTER_SIZE = 10;

// Flags of the tag header.
constexpr unsigned UNSYNCHRONISED = 0x80;
constexpr unsigned EXTENDED_HEADER = 0x40;
constexpr unsigned FOOTER = 0x10;

// Frames looked at in one tag. Real tags have a few dozen.
constexpr int MAX_FRAMES = 4096;

// A tag or a frame that is unsynchronised has to be decoded in memory before anything in it can be found.
constexpr std::uint64_t MAX_DECODED_SIZE = 64 * 1024 * 1024;

// Strings looked at in one frame, most of which have one.
constexpr std::size_t MAX_STRINGS = 4096;

// How much of a picture frame is read to find where its image starts.
constexpr std::uint64_t PICTURE_PREFIX_SIZE = 4096;

// The text frames, by their names in versions 2.3 and 2.4 and by those in 2.2.
constexpr CodedName FRAMES[] = {
  {"TIT2", "TITLE"}, {"TT2", "TITLE"},
  {"TPE1", "ARTIST"}, {"TP1", "ARTIST"},
  {"TALB", "ALBUM"}, {"TAL", "ALBUM"},
  {"TPE2", "ALBUMARTIST"}, {"TP2", "ALBUMARTIST"},
  {"TCON", "GENRE"}, {"TCO", "GENRE"},
  {"TDRC", "DATE"}, {"TYER", "DATE", 1}, {"TYE", "DATE", 1},
  {"TDRL", "RELEASEDATE", 2},
  {"TDOR", "ORIGINALDATE"}, {"TORY", "ORIGINALDATE", 1}, {"TOR", "ORIGINALDATE", 1},
  {"TRCK", "TRACKNUMBER"}, {"TRK", "TRACKNUMBER"},
  {"TPOS", "DISCNUMBER"}, {"TPA", "DISCNUMBER"},
  {"TCOM", "COMPOSER"}, {"TCM", "COMPOSER"},
  {"TEXT", "LYRICIST"}, {"TXT", "LYRICIST"},
  {"TPE3", "CONDUCTOR"}, {"TP3", "CONDUCTOR"},
  {"TPE4", "REMIXER"}, {"TP4", "REMIXER"},
  {"TCOP", "COPYRIGHT"}, {"TCR", "COPYRIGHT"},
  {"TENC", "ENCODEDBY"}, {"TEN", "ENCODEDBY"},
  {"TSSE", "ENCODING"}, {"TSS", "ENCODING"},
  {"TPUB", "LABEL"}, {"TPB", "LABEL"},
  {"TBPM", "BPM"}, {"TBP", "BPM"},
  {"TKEY", "INITIALKEY"}, {"TKE", "INITIALKEY"},
  {"TLAN", "LANGUAGE"}, {"TLA", "LANGUAGE"},
  {"TSRC", "ISRC"}, {"TRC", "ISRC"},
  {"TIT1", "GROUPING"}, {"TT1", "GROUPING"},
  {"TIT3", "SUBTITLE"}, {"TT3", "SUBTITLE"},
  {"TSST", "DISCSUBTITLE"},
  {"TMED", "MEDIA"}, {"TMT", "MEDIA"},
  {"TMOO", "MOOD"},
  {"TSOT", "TITLESORT"}, {"TST", "TITLESORT"},
  {"TSOP", "ARTISTSORT"}, {"TSP", "ARTISTSORT"},
  {"TSOA", "ALBUMSORT"}, {"TSA", "ALBUMSORT"},
  {"TSO2", "ALBUMARTISTSORT"}, {"TS2", "ALBUMARTISTSORT"},
  {"TSOC", "COMPOSERSORT"}, {"TSC", "COMPOSERSORT"},
  {"TCMP", "COMPILATION"}, {"TCP", "COMPILATION"},
};

/// Undoes unsynchronisation: every FF 00 back to FF.
Bytes resynchronised(ByteView bytes)
{
  Bytes out;
  out.reserve(bytes.size());
  for(std::size_t i = 0; i < bytes.size(); ++i) {
    out.push_back(bytes[i]);
    if(bytes[i] == 0xFF && i + 1 < bytes.size() && bytes[i + 1] == 0)
      ++i;
  }
  return out;
}

/// A 28-bit number of which every byte holds 7 bits.
std::optional<std::uint32_t> syncsafe(ByteView bytes, std::size_t offset)
{
  std::uint32_t value = 0;
  for(std::size_t i = offset; i < offset + 4; ++i) {
    if(bytes[i] & 0x80)
      return std::nullopt;
    value = value << 7 | bytes[i];
  }
  return value;
}

/// A part of a tag: bytes that are still in the file, or bytes that had to be decoded.
class Part {
public:
  Part(Reader &in, std::uint64_t offset, std::uint64_t size) : in_(&in), offset_(offset), size_(size) {}
  Part(Reader &in, Bytes decoded) :
    in_(&in), size_(decoded.size()), decoded_(std::make_shared<const Bytes>(std::move(decoded))) {}

  std::uint64_t size() const { return size_; }

  /// The part from \p offset on, at most \p size bytes of it.
  Part sub(std::uint64_t offset, std::uint64_t size) const
  {
    Part part(*this);
    part.offset_ += std::min(offset, size_);
    part.size_ = std::min(size, size_ - std::min(offset, size_));
    return part;
  }

  /// The \p length bytes at \p offset.
  std::optional<Bytes> read(std::uint64_t offset, std::size_t length) const
  {
    if(offset > size_ || length > size_ - offset)
      return std::nullopt;
    if(!decoded_)
      return in_->read(offset_ + offset, length);
    const auto begin = decoded_->begin() + static_cast<std::ptrdiff_t>(offset_ + offset);
    return Bytes(begin, begin + static_cast<std::ptrdiff_t>(length));
  }

  /// Whether the part is not larger than text may be. It counts as text of the file from then on.
  bool takeText() const { return in_->takeText(size_); }

  /// The part with its unsynchronisation undone.
  std::optional<Part> resynchronise() const
  {
    if(size_ > MAX_DECODED_SIZE)
      return std::nullopt;
    const auto size = static_cast<std::size_t>(size_);
    // Only the decoded bytes are read from then on.
    const auto bytes = decoded_ ? read(0, size) : in_->readOnce(offset_, size);
    if(!bytes)
      return std::nullopt;
    return Part(*in_, resynchronised(*bytes));
  }

  /// \p picture with this part as its image.
  Picture imageOf(Picture picture) const
  {
    if(!decoded_)
      return PictureAccess::at(std::move(picture), offset_, size_);
    return PictureAccess::holding(std::move(picture), *read(0, static_cast<std::size_t>(size_)));
  }

private:
  Reader *in_;
  std::uint64_t offset_ = 0;
  std::uint64_t size_;
  std::shared_ptr<const Bytes> decoded_;
};

/// The encodings a frame states for its text in its first byte.
enum Encoding { Latin1 = 0, Utf16WithMark = 1, Utf16Be = 2, Utf8 = 3 };

bool isWide(unsigned encoding)
{
  return encoding == Utf16WithMark || encoding == Utf16Be;
}

/// Splits \p text at its terminators, one zero byte or two by \p encoding.
std::vector<ByteView> strings(ByteView text, unsigned encoding)
{
  std::vector<ByteView> result;
  const std::size_t step = isWide(encoding) ? 2 : 1;
  std::size_t begin = 0;
  for(std::size_t i = 0; i + step <= text.size() && result.size() < MAX_STRINGS; i += step) {
    if(text[i] == 0 && text[i + step - 1] == 0) {
      result.push_back(text.sub(begin, i - begin));
      begin = i + step;
    }
  }
  if(begin < text.size())
    result.push_back(text.sub(begin));
  return result;
}

std::string decoded(ByteView string, unsigned encoding)
{
  switch(encoding) {
  case Latin1: return fromLatin1(string);
  case Utf16WithMark: return fromUtf16WithMark(string);
  case Utf16Be: return fromUtf16Be(string);
  case Utf8: return fromUtf8(string);
  default: return {};
  }
}

/// The values of a text frame, or of the text after \p skipped strings. When only the first string has a
/// byte-order mark, the ones after it are read in its order.
std::vector<std::string> values(ByteView text, unsigned encoding)
{
  const std::vector<ByteView> parts = strings(text, encoding);
  const bool littleEndian = encoding == Utf16WithMark && !parts.empty() && parts.front().be16(0) == 0xFFFE;
  std::vector<std::string> result;
  for(const ByteView part : parts) {
    const bool unmarked = part.be16(0) != 0xFFFE && part.be16(0) != 0xFEFF;
    result.push_back(littleEndian && unmarked ? fromUtf16Le(part) : decoded(part, encoding));
  }
  return result;
}

/// The name for a reference to a genre: a number of the ID3v1 list, or one of two abbreviations.
std::string genreOf(std::string_view reference)
{
  if(reference == "RX")
    return "Remix";
  if(reference == "CR")
    return "Cover";
  if(reference.empty() || reference.size() > 3 || reference.find_first_not_of("0123456789") != std::string_view::npos)
    return {};
  std::size_t number = 0;
  for(const char c : reference)
    number = number * 10 + static_cast<std::size_t>(c - '0');
  return std::string(id3v1Genre(number));
}

/// A genre as a name. Version 2.3 writes references as "(13)" and may add its own words after them, which
/// are more precise and win; version 2.4 writes the bare number. "((" stands for a parenthesis that is no reference.
std::string genreName(std::string_view value)
{
  std::string_view rest = value;
  std::string_view reference;
  while(rest.size() > 2 && rest[0] == '(' && rest[1] != '(') {
    const std::size_t end = rest.find(')');
    if(end == std::string_view::npos)
      break;
    const std::string_view inside = rest.substr(1, end - 1);
    if(inside != "RX" && inside != "CR" && inside.find_first_not_of("0123456789") != std::string_view::npos)
      break;
    if(reference.empty())
      reference = inside;
    rest.remove_prefix(end + 1);
  }
  if(rest.size() >= 2 && rest[0] == '(' && rest[1] == '(')
    rest.remove_prefix(1);
  const std::string words = trimmed(rest);
  if(words.empty())
    return genreOf(reference);
  if(reference.empty()) {
    if(std::string name = genreOf(words); !name.empty())
      return name;
    if(words.find_first_not_of("0123456789") == std::string::npos)
      return {};
  }
  return words;
}

class TagReader {
public:
  TagReader(TagBlock &block, std::deque<Picture> &pictures, int version, bool unsynchronised) :
    block_(block), pictures_(pictures), version_(version), unsynchronised_(unsynchronised) {}

  void readFrames(const Part &frames)
  {
    const std::size_t idSize = version_ == 2 ? 3 : 4;
    const std::size_t headerSize = version_ == 2 ? 6 : 10;
    std::uint64_t position = 0;
    for(int i = 0; i < MAX_FRAMES; ++i) {
      const auto bytes = frames.read(position, headerSize);
      if(!bytes)
        return;
      const ByteView header(*bytes);
      std::string id(header.sub(0, idSize).chars());
      // iTunes has written the names of version 2.2 into tags of version 2.3, filled up with a space or a zero.
      if(idSize == 4 && (id[3] == ' ' || id[3] == '\0'))
        id.pop_back();
      // Padding, or anything else that is no frame, ends the frames.
      if(!std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }))
        return;
      std::uint64_t size = 0;
      if(version_ == 2) {
        size = header.be(3, 3);
      }
      else if(version_ == 3) {
        size = header.be32(4);
      }
      else {
        const auto stated = syncsafe(header, 4);
        if(!stated)
          return;
        size = *stated;
      }
      position += headerSize;
      if(size > frames.size() - position)
        return;
      if(wants(id)) {
        if(const auto content = contentOf(frames.sub(position, size), version_ == 2 ? 0 : header[9], !isPicture(id)))
          readFrame(id, *content);
      }
      position += size;
    }
  }

private:
  static bool isPicture(std::string_view id) { return id == "APIC" || id == "PIC"; }
  static bool isUserText(std::string_view id) { return id == "TXXX" || id == "TXX"; }
  static bool isLanguageText(std::string_view id) { return id == "COMM" || id == "COM" || id == "USLT" || id == "ULT"; }
  static bool wants(std::string_view id) { return id[0] == 'T' || isPicture(id) || isLanguageText(id); }

  /// The content of the frame \p part without what its format flags put before it, or nothing if it is compressed or encrypted, or
  /// more text than a file may have.
  std::optional<Part> contentOf(const Part &part, unsigned flags, bool isText) const
  {
    std::uint64_t skipped = 0;
    bool unsynchronised = false;
    if(version_ == 3) {
      if(flags & (0x80 | 0x40))
        return std::nullopt;
      if(flags & 0x20)
        skipped += 1; // the group the frame belongs to
    }
    else if(version_ == 4) {
      if(flags & (0x08 | 0x04))
        return std::nullopt;
      if(flags & 0x40)
        skipped += 1; // the group the frame belongs to
      if(flags & 0x01)
        skipped += 4; // the length of the frame before unsynchronisation
      unsynchronised = unsynchronised_ || (flags & 0x02);
    }
    if(skipped > part.size())
      return std::nullopt;
    const Part content = part.sub(skipped, part.size() - skipped);
    // Before it is decoded, which would read all of it.
    if(isText && !content.takeText())
      return std::nullopt;
    return unsynchronised ? content.resynchronise() : content;
  }

  void readFrame(const std::string &id, const Part &content)
  {
    if(isPicture(id)) {
      readPicture(id == "PIC", content);
      return;
    }
    const auto bytes = content.read(0, static_cast<std::size_t>(content.size()));
    if(!bytes || bytes->empty())
      return;
    const ByteView frame(*bytes);
    const unsigned encoding = frame[0];
    if(isLanguageText(id)) {
      // A language, a description and the text.
      const auto parts = values(frame.sub(4), encoding);
      if(parts.size() < 2)
        return;
      const bool lyrics = id == "USLT" || id == "ULT";
      const std::string name = trimmed(parts[0]).empty() ? (lyrics ? "LYRICS" : "COMMENT") : "";
      block_.add(KnownName {name}, parts[0].empty() ? id : id + ':' + parts[0], parts[1], languageOf(frame.sub(1, 3)));
    }
    else if(isUserText(id)) {
      // A description, which says what the values are, and the values.
      const auto parts = values(frame.sub(1), encoding);
      if(parts.size() < 2)
        return;
      KnownName known = freeFormName(parts[0]);
      known.preference += USER_TEXT;
      const std::string native = id + ':' + parts[0];
      for(std::size_t i = 1; i < parts.size(); ++i)
        block_.add(known, native, parts[i]);
    }
    else {
      const CodedName *code = findCode(FRAMES, id);
      const KnownName known = code ? KnownName {std::string(code->name), code->preference} : KnownName {};
      for(const std::string &value : values(frame.sub(1), encoding))
        block_.add(known, id, known.name == "GENRE" ? genreName(trimmed(value)) : value);
    }
  }

  void readPicture(bool version2, const Part &content)
  {
    const auto bytes = content.read(0, static_cast<std::size_t>(std::min(content.size(), PICTURE_PREFIX_SIZE)));
    if(!bytes)
      return;
    // The encoding of the description, the type of the image, what it shows, the description and the image.
    const ByteView prefix(*bytes);
    const unsigned encoding = prefix[0];
    std::string type;
    std::size_t position = 1;
    if(version2) {
      type = fromLatin1(prefix.sub(1, 3));
      position += 3;
    }
    else {
      const ByteView stated = untilNul(prefix.sub(1));
      type = fromLatin1(stated);
      position += stated.size() + 1;
    }
    // A link to an image elsewhere is no image.
    if(trimmed(type) == "-->")
      return;
    Picture picture;
    picture.mimeType = imageType(type);
    picture.type = static_cast<PictureType>(prefix[position] <= 20 ? prefix[position] : 0);
    position += 1;
    const std::size_t step = isWide(encoding) ? 2 : 1;
    std::size_t end = position;
    while(end + step <= prefix.size() && (prefix[end] != 0 || prefix[end + step - 1] != 0))
      end += step;
    if(end + step > prefix.size() || end + step >= content.size())
      return;
    picture.description = trimmed(decoded(prefix.sub(position, end - position), encoding));
    pictures_.push_back(content.sub(end + step, content.size() - (end + step)).imageOf(std::move(picture)));
  }

  static std::string languageOf(ByteView code)
  {
    const bool stated = std::all_of(code.begin(), code.end(), [](std::uint8_t c) { return c > 0x20 && c < 0x7F; });
    return stated ? std::string(code.chars()) : std::string();
  }

  // Frames where a tagger chose the name rank after the ones ID3v2 defines.
  static constexpr int USER_TEXT = 10;

  TagBlock &block_;
  std::deque<Picture> &pictures_;
  const int version_;
  const bool unsynchronised_;
};

}  // namespace

std::optional<std::uint64_t> sizeOf(ByteView header, std::string_view magic)
{
  if(header.size() < HEADER_SIZE || !header.contains(magic))
    return std::nullopt;
  const unsigned version = header[3];
  const auto size = syncsafe(header, 6);
  if(version < 2 || version > 4 || header[4] == 0xFF || !size)
    return std::nullopt;
  return HEADER_SIZE + std::uint64_t {*size} + (version == 4 && header[5] & FOOTER ? FOOTER_SIZE : 0);
}

bool read(Reader &in, std::uint64_t offset, std::uint64_t available, TagBlock &block, std::deque<Picture> &pictures,
          std::string_view magic)
{
  if(available < HEADER_SIZE)
    return false;
  const auto header = in.read(offset, HEADER_SIZE);
  const auto stated = header ? sizeOf(*header, magic) : std::nullopt;
  if(!stated)
    return false;
  const int version = (*header)[3];
  const unsigned flags = (*header)[5];
  // In version 2.2 the bit marks a compressed tag, for which no scheme was ever defined.
  if(version == 2 && flags & EXTENDED_HEADER)
    return false;
  const std::uint64_t footer = version == 4 && flags & FOOTER ? FOOTER_SIZE : 0;
  const std::uint64_t size = std::min(*stated, available);
  if(size < HEADER_SIZE + footer)
    return false;

  Part body(in, offset + HEADER_SIZE, size - HEADER_SIZE - footer);
  const bool unsynchronised = flags & UNSYNCHRONISED;
  if(version < 4 && unsynchronised) {
    // The frames of these versions are unsynchronised together, those of 2.4 one by one.
    const auto decoded = body.resynchronise();
    if(!decoded)
      return false;
    body = *decoded;
  }
  if(version > 2 && flags & EXTENDED_HEADER) {
    const auto bytes = body.read(0, 4);
    if(!bytes)
      return false;
    // 2.3 counts the bytes after the number, 2.4 counts the number as well.
    const std::uint64_t length = version == 3 ? ByteView(*bytes).be(0, 4) + 4 : syncsafe(*bytes, 0).value_or(0);
    if(length < 4 || length > body.size())
      return false;
    body = body.sub(length, body.size() - length);
  }
  TagReader(block, pictures, version, unsynchronised).readFrames(body);
  return true;
}

}  // namespace tagcomp::id3v2
