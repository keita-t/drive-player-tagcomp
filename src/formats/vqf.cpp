// SPDX-License-Identifier: Apache-2.0
#include <algorithm>
#include <optional>
#include <string>

#include "core/names.h"
#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

// "TWIN", a version of eight digits and the size of the chunks in front of the audio.
constexpr std::uint64_t FILE_HEADER_SIZE = 16;
// A name of four characters and a 32-bit size. The audio has the name alone, and goes on to the end of the file.
constexpr std::size_t NAME_SIZE = 4;
constexpr std::uint64_t CHUNK_HEADER_SIZE = 8;

// Chunks looked at; a file has about half a dozen.
constexpr int MAX_CHUNKS = 64;

// The chunks with text. The others are about the audio, or for programs of NTT and Yamaha.
constexpr CodedName TEXTS[] = {
  {"NAME", "TITLE"},
  {"AUTH", "ARTIST"},
  {"SING", "ARTIST", 1},
  {"ALBM", "ALBUM"},
  {"GENR", "GENRE"},
  {"YEAR", "DATE"},
  {"TRCK", "TRACKNUMBER"},
  {"TRAC", "TRACKNUMBER", 1},
  {"COMT", "COMMENT"},
  {"NOTE", "COMMENT", 1},
  {"(c) ", "COPYRIGHT"},
  {"MUSC", "COMPOSER"},
  {"WORD", "LYRICIST"},
  {"LYRC", "LYRICS"},
  {"ARNG", "ARRANGER"},
  {"CDCT", "CONDUCTOR"},
  {"PROD", "PRODUCER"},
  {"REMX", "REMIXER"},
  {"LABL", "LABEL"},
  {"ISRC", "ISRC"},
  {"BAND", ""},
  {"PRSN", ""},
  {"FILE", ""},
};

/// The value of a chunk. A year and a track are text or a 16-bit number. The month can follow the year in a byte, which is zero if nobody
/// has said it. No text starts with a byte as small as these numbers do.
std::string valueOf(ByteView data, const KnownName &known)
{
  if((known.name == "DATE" || known.name == "TRACKNUMBER") && data.size() >= 2 && data.size() <= 4 && data[0] < 0x20) {
    std::string number = data.be16(0) > 0 ? std::to_string(data.be16(0)) : std::string();
    if(const unsigned month = data[2]; known.name == "DATE" && !number.empty() && month >= 1 && month <= 12)
      number += (month < 10 ? "-0" : "-") + std::to_string(month);
    return number;
  }
  return fromUtf8OrLatin1(data);
}

/// TwinVQ, a codec of NTT that Yamaha sold as SoundVQ.
class VqfReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    TagBlock block(tags_, TagForm::VqfChunks);
    std::uint32_t kilobits = 0;
    std::optional<std::uint64_t> statedSize;
    std::uint64_t position = FILE_HEADER_SIZE;
    for(int i = 0; i < MAX_CHUNKS; ++i) {
      const auto name = in_.read(position, NAME_SIZE);
      if(!name)
        break;
      if(ByteView(*name).contains("DATA")) {
        // All frames have the same size.
        const std::uint64_t rest = in_.size() - position - NAME_SIZE;
        if(kilobits > 0)
          setDuration(static_cast<double>(std::min(statedSize.value_or(rest), rest)) * 8.0 / kilobits);
        break;
      }
      const auto header = in_.read(position, CHUNK_HEADER_SIZE);
      if(!header)
        break;
      const std::uint32_t size = ByteView(*header).be32(NAME_SIZE);
      position += CHUNK_HEADER_SIZE;
      if(ByteView(*name).contains("COMM") && size >= 8) {
        // The channels and the bit rate of all of them together.
        if(const auto format = in_.read(position, 8))
          kilobits = ByteView(*format).be32(4);
      }
      else if(ByteView(*name).contains("DSIZ") && size >= 4) {
        if(const auto stated = in_.read(position, 4))
          statedSize = ByteView(*stated).be32(0);
      }
      else if(findCode(TEXTS, ByteView(*name).chars())) {
        const KnownName known = knownName(TEXTS, ByteView(*name).chars());
        if(const auto text = in_.readText(position, size))
          block.add(known, ByteView(*name).chars(), valueOf(*text, known));
      }
      position += size;
    }
    return true;
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeVqfReader(Reader &in)
{
  return std::make_unique<VqfReader>(in);
}

}  // namespace tagcomp
