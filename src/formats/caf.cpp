// SPDX-License-Identifier: Apache-2.0
#include <cmath>
#include <optional>

#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

// "caff", a version and flags.
constexpr std::uint64_t FILE_HEADER_SIZE = 8;
// A type of four characters and a 64-bit size.
constexpr std::uint64_t CHUNK_HEADER_SIZE = 12;
constexpr std::uint64_t DESCRIPTION_SIZE = 32;
// The numbers of packets and valid frames, and of the frames to leave out at either end.
constexpr std::uint64_t PACKET_TABLE_HEADER_SIZE = 24;
// The audio data start with a count of the edits made to them.
constexpr std::uint64_t EDIT_COUNT_SIZE = 4;

// Chunks looked at; a file has a handful.
constexpr int MAX_CHUNKS = 64;

/// The Core Audio Format.
///
/// A file is a flat list of chunks, which the reader walks by their headers, past the audio: the packet table, which a
/// format with a variable rate is timed by, mostly follows it. The format has no place for a picture.
class CafReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    std::optional<Bytes> description;
    std::optional<Bytes> packetTable;
    std::optional<Bytes> information;
    std::optional<std::uint64_t> audioSize;
    std::uint64_t position = FILE_HEADER_SIZE;
    for(int i = 0; i < MAX_CHUNKS; ++i) {
      const auto header = in_.read(position, CHUNK_HEADER_SIZE);
      if(!header)
        break;
      const ByteView chunk(*header);
      position += CHUNK_HEADER_SIZE;
      const std::uint64_t rest = in_.size() - position;
      // The audio of a recording that was not finished has the size -1. That, and any other size the file does not have, means
      // everything up to the end.
      const std::uint64_t stated = chunk.be64(4);
      const std::uint64_t size = std::min(stated, rest);
      if(chunk.contains("desc") && !description && size >= DESCRIPTION_SIZE)
        description = in_.read(position, DESCRIPTION_SIZE);
      else if(chunk.contains("pakt") && !packetTable && size >= PACKET_TABLE_HEADER_SIZE)
        packetTable = in_.read(position, PACKET_TABLE_HEADER_SIZE);
      else if(chunk.contains("info") && !information)
        information = in_.readText(position, size);
      else if(chunk.contains("data") && !audioSize)
        audioSize = size - std::min(size, EDIT_COUNT_SIZE);
      if(stated > rest)
        break;
      position += size;
    }
    if(information)
      readInformation(*information);
    if(description)
      readLength(*description, packetTable, audioSize);
    return true;
  }

private:
  /// A count and as many pairs of a name and a value, each ending with a zero.
  void readInformation(ByteView data)
  {
    TagBlock block(tags_, TagForm::CafInformation);
    const std::uint32_t count = data.be32(0);
    ByteView rest = data.sub(4);
    for(std::uint32_t i = 0; i < count && !rest.empty(); ++i) {
      const ByteView name = untilNul(rest);
      rest = rest.sub(name.size() + 1);
      const ByteView value = untilNul(rest);
      rest = rest.sub(value.size() + 1);
      const std::string native = fromUtf8(name);
      block.add(freeFormName(native), native, fromUtf8(value));
    }
  }

  void readLength(ByteView description, const std::optional<Bytes> &packetTable, std::optional<std::uint64_t> audioSize)
  {
    const double sampleRate = doubleOf(description.be64(0));
    if(!std::isfinite(sampleRate) || sampleRate <= 0)
      return;
    // The packet table counts the frames without those the encoder has added at both ends.
    if(const std::uint64_t frames = packetTable ? ByteView(*packetTable).be64(8) : 0; frames > 0 && frames <= INT64_MAX) {
      setDuration(static_cast<double>(frames) * 1000.0 / sampleRate);
      return;
    }
    // All packets of a format with a constant rate have the same size.
    const std::uint32_t bytesPerPacket = description.be32(16);
    const std::uint32_t framesPerPacket = description.be32(20);
    if(audioSize && bytesPerPacket > 0)
      setDuration(static_cast<double>(*audioSize / bytesPerPacket) * framesPerPacket * 1000.0 / sampleRate);
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeCafReader(Reader &in)
{
  return std::make_unique<CafReader>(in);
}

}  // namespace tagcomp
