// SPDX-License-Identifier: Apache-2.0
#include <iterator>
#include <utility>

#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

// The name of a chunk, its size, which counts these as well, and a version.
constexpr std::uint64_t CHUNK_HEADER_SIZE = 10;

// Chunks looked at: a file has its header, its properties, its description and one for each stream.
constexpr int MAX_CHUNKS = 64;

/// RealMedia.
///
/// A file is a list of chunks, of which those that describe it come before the one with the media. The older format of files which
/// only hold RealAudio is another one and not read. The format has no place for a picture.
class RealMediaReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    std::uint64_t position = 0;
    for(int i = 0; i < MAX_CHUNKS; ++i) {
      const auto bytes = in_.read(position, CHUNK_HEADER_SIZE);
      if(!bytes)
        break;
      const ByteView header(*bytes);
      const std::uint64_t size = header.be32(4);
      if(header.contains("DATA") || size < CHUNK_HEADER_SIZE)
        break;
      const std::uint64_t dataStart = position + CHUNK_HEADER_SIZE;
      if(header.contains("PROP")) {
        // Two bit rates, two packet sizes, the number of packets and the length in milliseconds.
        if(const auto data = in_.readText(dataStart, size - CHUNK_HEADER_SIZE))
          setDuration(ByteView(*data).be32(20));
      }
      else if(header.contains("CONT")) {
        if(const auto data = in_.readText(dataStart, size - CHUNK_HEADER_SIZE))
          readContent(*data);
      }
      position += size;
    }
    return true;
  }

private:
  /// Four strings, each after its length. They do not tell their encoding.
  void readContent(ByteView data)
  {
    constexpr std::pair<const char *, const char *> FIELDS[] = {
      {"TITLE", "title"}, {"ARTIST", "author"}, {"COPYRIGHT", "copyright"}, {"COMMENT", "comment"}};
    TagBlock block(tags_, TagForm::RealMediaContent);
    std::size_t position = 0;
    for(const auto &[name, native] : FIELDS) {
      const std::size_t length = data.be16(position);
      if(!data.has(position, 2) || !data.has(position + 2, length))
        return;
      block.add(name, native, fromUtf8OrLatin1(data.sub(position + 2, length)));
      position += 2 + length;
    }
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeRealMediaReader(Reader &in)
{
  return std::make_unique<RealMediaReader>(in);
}

}  // namespace tagcomp
