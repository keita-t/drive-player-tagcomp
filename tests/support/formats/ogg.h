// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_OGG_H
#define TAGCOMP_TESTS_SUPPORT_OGG_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "support/bytes.h"

/// Ogg files, page by page, and the header packets of the codecs in them.
namespace build::ogg {

struct PageOptions {
  bool beginsStream = false;
  /// The first packet is the rest of one that began on an earlier page.
  bool continued = false;
  /// The last packet goes on on the next page. Its size has to be a multiple of 255.
  bool unfinished = false;
  bool wrongChecksum = false;
};

inline std::uint32_t checksum(const Data &page)
{
  std::uint32_t sum = 0;
  for(const char c : page) {
    sum ^= static_cast<std::uint32_t>(static_cast<unsigned char>(c)) << 24;
    for(int i = 0; i < 8; ++i)
      sum = sum & 0x80000000 ? sum << 1 ^ 0x04C11DB7 : sum << 1;
  }
  return sum;
}

inline Data page(std::uint32_t serial, std::uint32_t sequence, std::int64_t granule, const std::vector<Data> &packets, const PageOptions &options = {})
{
  Data lacing;
  Data body;
  for(std::size_t i = 0; i < packets.size(); ++i) {
    lacing += Data(packets[i].size() / 255, '\xFF');
    if(!options.unfinished || i + 1 < packets.size())
      lacing += static_cast<char>(packets[i].size() % 255);
    body += packets[i];
  }
  const unsigned flags = (options.continued ? 1U : 0U) | (options.beginsStream ? 2U : 0U);
  const Data start = "OggS" + bytes({0, flags}) + le64(static_cast<std::uint64_t>(granule)) + le32(serial) + le32(sequence);
  const Data end = byte(static_cast<unsigned>(lacing.size())) + lacing + body;
  return start + le32(checksum(start + zeros(4) + end) ^ (options.wrongChecksum ? 1U : 0U)) + end;
}

using Fields = std::vector<std::pair<std::string, std::string>>;

inline Data comment(const Fields &fields)
{
  Data out = le32(7) + "fixture" + le32(fields.size());
  for(const auto &[name, value] : fields) {
    const Data field = name + '=' + value;
    out += le32(field.size()) + field;
  }
  return out;
}

inline std::string base64(const Data &data)
{
  constexpr char DIGITS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for(std::size_t i = 0; i < data.size(); i += 3) {
    const auto at = [&](std::size_t offset) { return i + offset < data.size() ? static_cast<unsigned char>(data[i + offset]) : 0U; };
    const std::uint32_t bits = at(0) << 16 | at(1) << 8 | at(2);
    for(std::size_t digit = 0; digit < 4; ++digit)
      out += i + digit > data.size() ? '=' : DIGITS[bits >> (18 - 6 * digit) & 0x3F];
  }
  return out;
}

/// A picture as a field of a comment has it: a metadata block of FLAC in base64.
inline std::string picture(unsigned type, const std::string &mimeType, const std::string &description, const Data &image)
{
  return base64(be32(type) + be32(mimeType.size()) + mimeType + be32(description.size()) + description + zeros(16) + be32(image.size()) + image);
}

struct Theora {
  std::uint32_t numerator = 25;
  std::uint32_t denominator = 1;
  unsigned keyframeShift = 6;
  std::uint32_t version = 0x030201;
};

inline Data theoraHeader(const Theora &theora = {})
{
  return "\x80theora" + be24(theora.version) + be16(20) + be16(15) + be24(320) + be24(240) + zeros(2) + be32(theora.numerator) +
         be32(theora.denominator) + be24(1) + be24(1) + zeros(4) + be16((theora.keyframeShift & 0x1F) << 5);
}

inline Data theoraComment(const Fields &fields = {}) { return "\x81theora" + comment(fields); }
inline std::int64_t theoraGranule(std::int64_t keyframe, std::int64_t since) { return keyframe << 6 | since; }

inline Data vorbisHeader(std::uint32_t sampleRate = 44100)
{
  return "\x01vorbis" + le32(0) + byte(2) + le32(sampleRate) + le32(0) + le32(128000) + le32(0) + bytes({0xB8, 1});
}

inline Data vorbisComment(const Fields &fields = {}) { return "\x03vorbis" + comment(fields) + byte(1); }
inline Data opusHeader(unsigned preSkip) { return "OpusHead" + bytes({1, 2}) + le16(preSkip) + le32(48000) + zeros(3); }
inline Data opusComment(const Fields &fields) { return "OpusTags" + comment(fields); }

/// FLAC in Ogg: the mapping's own fields, the marker of a FLAC file and the block with the properties of the stream.
inline Data flacHeader(std::uint32_t sampleRate)
{
  return "\x7F" "FLAC" + bytes({1, 0, 0, 1}) + "fLaC" + bytes({0, 0, 0, 34}) + zeros(10) + be24(sampleRate << 4) + zeros(21);
}

inline Data flacComment(const Fields &fields)
{
  const Data block = comment(fields);
  return byte(0x84) + be24(block.size()) + block;
}

inline Data speexHeader(std::uint32_t sampleRate) { return "Speex   " + zeros(28) + le32(sampleRate) + zeros(40); }

/// A video stream of Ogg Media with \p framesPerSecond pictures a second.
inline Data oggMediaVideoHeader(std::uint64_t framesPerSecond)
{
  return "\x01video" + zeros(3) + "XVID" + le32(52) + le64(10000000 / framesPerSecond) + le64(1) + le32(0) + le32(0) + le16(24) + le16(0) + le32(320) + le32(240);
}

inline Data oggMediaAudioHeader(std::uint32_t sampleRate)
{
  return "\x01" "audio" + zeros(3) + "0001" + le32(52) + le64(10000000) + le64(sampleRate) + le32(1) + le32(0) + le16(16) + le16(0) + le16(2) + le16(4) + le32(sampleRate * 4);
}

inline Data oggMediaComment(const Fields &fields) { return vorbisComment(fields); }

}  // namespace build::ogg

#endif
