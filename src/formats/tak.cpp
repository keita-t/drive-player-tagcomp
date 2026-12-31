// SPDX-License-Identifier: Apache-2.0
#include "formats/formatreader.h"
#include "tagforms/apev2.h"

namespace tagcomp {

namespace {

constexpr std::uint64_t MAGIC_SIZE = 4;
// A type, whose highest bit has no meaning here, and a 24-bit size.
constexpr std::uint64_t BLOCK_HEADER_SIZE = 4;

// Blocks looked at; a file has about half a dozen.
constexpr int MAX_BLOCKS = 64;

enum BlockType { End = 0, StreamInformation = 1 };

/// TAK, a lossless codec by Thomas Becker.
///
/// A file is a magic, blocks with what a player has to know, the audio, and an APE tag.
class TakReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    std::uint64_t position = MAGIC_SIZE;
    for(int i = 0; i < MAX_BLOCKS; ++i) {
      const auto header = in_.read(position, BLOCK_HEADER_SIZE);
      if(!header)
        break;
      const int type = header->front() & 0x7F;
      const std::uint64_t size = ByteView(*header).le(1, 3);
      position += BLOCK_HEADER_SIZE;
      if(type == StreamInformation)
        readLength(position, size);
      if(type == End || type == StreamInformation)
        break;
      position += size;
    }
    TagBlock block(tags_, TagForm::Apev2);
    apev2::readAtEnd(in_, block, pictures_);
    return true;
  }

private:
  void readLength(std::uint64_t offset, std::uint64_t size)
  {
    // A number starts at the lowest bit that the one before it has left: 14 bits about the encoder and the size of a frame, 35 for the
    // samples, 3 for the kind of data, and 18 for the sample rate, which counts from 6000.
    constexpr std::size_t LENGTH = 9;
    const auto bytes = size >= LENGTH ? in_.read(offset, LENGTH) : std::nullopt;
    if(!bytes)
      return;
    const ByteView information(*bytes);
    const std::uint64_t samples = information.le64(0) >> 14 & 0x7FFFFFFFF;
    const std::uint64_t sampleRate = (information.le(6, 3) >> 4 & 0x3FFFF) + 6000;
    setDuration(static_cast<double>(samples) * 1000.0 / static_cast<double>(sampleRate));
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeTakReader(Reader &in)
{
  return std::make_unique<TakReader>(in);
}

}  // namespace tagcomp
