// SPDX-License-Identifier: Apache-2.0
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/inflate.h"
#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

// The magic, six texts, where the music starts again, and the size the log has when it is decompressed, which is zero if it is not compressed.
constexpr std::uint64_t HEADER_SIZE = 428;
constexpr std::size_t FIRST_TEXT = 4;
constexpr std::size_t LOG_SIZE = 424;

// The log is read whole, because its length is only known at its end. Files are a few MiB at most.
constexpr std::uint64_t MAX_LOG_SIZE = 32 * 1024 * 1024;

// What a program does in one picture of the console.
constexpr double PICTURES_PER_SECOND = 60;

/// A text of the header. They follow each other in this order, filled up with zeros.
struct Field {
  std::string_view nativeName;
  std::string_view name;
  std::size_t size;
  /// What the program that adds headers has put in where nobody has said anything.
  std::string_view placeholder;
};

constexpr Field FIELDS[] = {
  {"Song", "TITLE", 32, "Unknown Song"},
  {"Game", "ALBUM", 32, "Unknown Game"},
  {"Copyright", "COPYRIGHT", 32, "Unknown Publisher"},
  {"Emulator", "ENCODING", 32, ""},
  {"Dumper", "ENCODEDBY", 32, "Unknown Person"},
  {"Comment", "COMMENT", 256, "Header added by YMAMP"},
};

/// GYM, a log of what a program wrote to the sound chips of a Mega Drive.
///
/// Such logs had no header at first. Those cannot be told from other files, and have nothing to say.
class GymReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    const auto header = in_.read(0, HEADER_SIZE);
    if(!header)
      return false;
    const ByteView bytes(*header);
    TagBlock block(tags_, TagForm::GymHeader);
    std::size_t position = FIRST_TEXT;
    for(const Field &field : FIELDS) {
      const std::string value = trimmed(fromUtf8OrLatin1(bytes.sub(position, field.size)));
      if(value != field.placeholder)
        block.add(field.name, field.nativeName, value);
      position += field.size;
    }
    if(const auto log = readLog(bytes.le32(LOG_SIZE)))
      setDuration(static_cast<double>(picturesIn(*log)) * 1000.0 / PICTURES_PER_SECOND);
    return true;
  }

private:
  std::optional<Bytes> readLog(std::uint64_t decompressedSize)
  {
    const std::uint64_t size = decompressedSize > 0 ? decompressedSize : in_.size() - HEADER_SIZE;
    if(size > MAX_LOG_SIZE)
      return std::nullopt;
    if(decompressedSize == 0)
      return in_.readOnce(HEADER_SIZE, static_cast<std::size_t>(size));
    const auto compressed = zlibData(in_, HEADER_SIZE);
    Bytes log = compressed ? Inflater(in_, *compressed).read(static_cast<std::size_t>(size)) : Bytes();
    return log.size() == size ? std::optional<Bytes>(std::move(log)) : std::nullopt;
  }

  static std::uint64_t picturesIn(ByteView log)
  {
    // The end of a picture, a register of the FM chip in either of its halves with a value, and a value for the other chip.
    enum Command { EndOfPicture = 0, FirstHalf = 1, SecondHalf = 2, OtherChip = 3 };
    std::uint64_t pictures = 0;
    for(std::size_t position = 0; position < log.size(); ++position) {
      switch(log[position]) {
      case EndOfPicture: ++pictures; break;
      case FirstHalf:
      case SecondHalf: position += 2; break;
      case OtherChip: position += 1; break;
      default: break;
      }
    }
    return pictures;
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeGymReader(Reader &in)
{
  return std::make_unique<GymReader>(in);
}

}  // namespace tagcomp
