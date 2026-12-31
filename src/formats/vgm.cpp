// SPDX-License-Identifier: Apache-2.0
#include "formats/vgm.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "core/inflate.h"
#include "core/names.h"
#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

constexpr std::string_view MAGIC = "Vgm ";

// The start of the header, up to the number of samples. Later versions have a longer one.
constexpr std::size_t HEADER_SIZE = 0x1C;
// Where the header says where the tag is, counted from here, and how many samples there are.
constexpr std::size_t TAG_OFFSET = 0x14;
constexpr std::size_t SAMPLE_COUNT = 0x18;
// Whatever the chips of the console ran at.
constexpr double SAMPLE_RATE = 44100;

constexpr std::string_view TAG_MAGIC = "Gd3 ";
// The magic, a version and the size of the strings.
constexpr std::size_t TAG_HEADER_SIZE = 12;

// The tag is mostly at the end, so everything before it has to be decompressed. Files with many recorded sounds have some 10 MiB.
constexpr std::uint64_t MAX_DECOMPRESSED_SIZE = 64 * 1024 * 1024;

// How much of a compressed file is read to find out what is inside. A name and what the first block starts with take a few hundred bytes.
constexpr std::uint64_t MAX_DETECTION_SIZE = 4096;

/// A string of the tag. It has them all in this order.
struct Field {
  std::string_view nativeName;
  std::string_view name;
  int preference = 0;
};

constexpr Field FIELDS[] = {
  {"Track name", "TITLE"},
  {"Track name (original)", "TITLE", 1},
  {"Game name", "ALBUM"},
  {"Game name (original)", "ALBUM", 1},
  {"System name", ""},
  {"System name (original)", ""},
  {"Author", "ARTIST"},
  {"Author (original)", "ARTIST", 1},
  {"Release date", "DATE"},
  {"Converted by", "ENCODEDBY"},
  {"Notes", "COMMENT"},
};

/// Whether the file is one of gzip, whatever is inside.
bool isGzip(Reader &in)
{
  const auto magic = in.read(0, 2);
  return magic && ByteView(*magic).contains("\x1F\x8B");
}

/// VGM, a log of what a program wrote to the sound chips of a console, by itself or compressed with gzip as VGZ.
class VgmReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    if(isGzip(in_))
      return readCompressed();
    const auto header = in_.read(0, HEADER_SIZE);
    if(!header || !ByteView(*header).contains(MAGIC))
      return false;
    if(const std::uint64_t position = readHeader(*header); in_.contains(position, TAG_HEADER_SIZE) && position > 0) {
      const auto tag = in_.read(position, TAG_HEADER_SIZE);
      // The strings of a tag that is cut off are read as far as they are there.
      const std::uint64_t start = position + TAG_HEADER_SIZE;
      if(const auto strings = tag ? in_.readText(start, std::min(sizeOfStrings(*tag), in_.size() - start)) : std::nullopt)
        readStrings(*strings);
    }
    return true;
  }

private:
  bool readCompressed()
  {
    Inflater data(in_, 0, Inflater::Form::Gzip);
    const Bytes header = data.read(HEADER_SIZE);
    if(!ByteView(header).contains(MAGIC))
      return false;
    const std::uint64_t position = readHeader(header);
    if(position < HEADER_SIZE || position > MAX_DECOMPRESSED_SIZE || !data.skip(position - HEADER_SIZE))
      return true;
    if(const std::uint64_t size = sizeOfStrings(data.read(TAG_HEADER_SIZE)); in_.takeText(size))
      readStrings(data.read(static_cast<std::size_t>(size)));
    return true;
  }

  /// Reads the length from \p header and returns where the tag is, or 0 if there is none.
  std::uint64_t readHeader(ByteView header)
  {
    setDuration(header.le32(SAMPLE_COUNT) * 1000.0 / SAMPLE_RATE);
    const std::uint64_t offset = header.le32(TAG_OFFSET);
    return offset > 0 ? TAG_OFFSET + offset : 0;
  }

  static std::uint64_t sizeOfStrings(ByteView tagHeader) { return tagHeader.contains(TAG_MAGIC) ? tagHeader.le32(8) : 0; }

  /// The strings are UTF-16, each with a zero behind it. The last one of a tag that was cut off has none, and is not whole.
  void readStrings(ByteView strings)
  {
    TagBlock block(tags_, TagForm::Gd3);
    std::size_t start = 0;
    for(const Field &field : FIELDS) {
      const std::size_t end = endOfString(strings, start, 2);
      if(!strings.has(end, 2))
        return;
      block.add(KnownName {std::string(field.name), field.preference}, field.nativeName, fromUtf16Le(strings.sub(start, end - start)));
      start = end + 2;
    }
  }
};

}  // namespace

bool isVgm(Reader &in)
{
  const auto start = isGzip(in) ? Inflater(in, 0, Inflater::Form::Gzip, MAX_DETECTION_SIZE).read(MAGIC.size()) : in.read(0, MAGIC.size());
  return start && ByteView(*start).contains(MAGIC);
}

std::unique_ptr<FormatReader> makeVgmReader(Reader &in)
{
  return std::make_unique<VgmReader>(in);
}

}  // namespace tagcomp
