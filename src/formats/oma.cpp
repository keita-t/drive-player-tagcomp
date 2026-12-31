// SPDX-License-Identifier: Apache-2.0
#include <algorithm>
#include <array>

#include "formats/formatreader.h"
#include "tagforms/id3v2.h"

namespace tagcomp {

namespace {

// "EA3", the size of this header, the ID of a key, and the codec with its parameters.
constexpr std::uint64_t HEADER_SIZE = 96;
constexpr std::size_t CODEC_OFFSET = 32;

// What the header of the ID3v2 tag starts with in this format.
constexpr std::string_view TAG_MAGIC = "ea3";

/// OpenMG audio, the files of SonicStage and of the players that went with it.
///
/// A file can start with an ID3v2 tag that has a magic of its own, and goes on with a header that names the codec and with the
/// frames. These do not have to be decoded to know their number, so the length of an encrypted file is known as well.
class OmaReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    const auto start = in_.read(0, id3v2::HEADER_SIZE);
    if(!start)
      return false;
    const std::uint64_t tagSize = id3v2::sizeOf(*start, TAG_MAGIC).value_or(0);
    const auto header = in_.contains(tagSize, HEADER_SIZE) ? in_.read(tagSize, HEADER_SIZE) : std::nullopt;
    const bool hasHeader = header && ByteView(*header).contains("EA3");
    bool hasTag = false;
    if(tagSize > 0) {
      TagBlock block(tags_, TagForm::Id3v2);
      hasTag = id3v2::read(in_, 0, std::min(tagSize, in_.size()), block, pictures_, TAG_MAGIC);
    }
    if(hasHeader)
      readLength(*header, tagSize);
    return hasHeader || hasTag;
  }

private:
  void readLength(ByteView header, std::uint64_t headerStart)
  {
    enum Codec { Atrac3 = 0, Atrac3Plus = 1, Lpcm = 4 };
    constexpr std::array<double, 5> SAMPLE_RATES {32000, 44100, 48000, 88200, 96000};

    const std::uint64_t dataStart = headerStart + std::max<std::uint64_t>(header.be16(4), HEADER_SIZE);
    if(dataStart >= in_.size())
      return;
    const auto parameters = static_cast<std::uint32_t>(header.be(CODEC_OFFSET + 1, 3));
    // The size of a frame is stated in units of 8 bytes.
    const std::uint64_t statedSize = std::uint64_t {parameters & 0x3FF} * 8;
    const std::size_t rate = parameters >> 13 & 0x7;
    std::uint64_t frameSize = 0;
    double samples = 0;
    double sampleRate = rate < SAMPLE_RATES.size() ? SAMPLE_RATES[rate] : 0;
    switch(header[CODEC_OFFSET]) {
    case Atrac3:
      frameSize = statedSize;
      samples = 1024;
      break;
    case Atrac3Plus:
      frameSize = statedSize + 8;
      samples = 2048;
      break;
    case Lpcm:
      // Always 16-bit stereo at one rate.
      frameSize = 4;
      samples = 1;
      sampleRate = 44100;
      break;
    default:
      return;
    }
    if(frameSize > 0 && sampleRate > 0)
      setDuration(static_cast<double>((in_.size() - dataStart) / frameSize) * samples * 1000.0 / sampleRate);
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeOmaReader(Reader &in)
{
  return std::make_unique<OmaReader>(in);
}

}  // namespace tagcomp
