// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_TESTS_SUPPORT_OTHERS_H
#define TAGCOMP_TESTS_SUPPORT_OTHERS_H

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "bytes.h"

namespace build {

using Pairs = std::vector<std::pair<std::string, std::string>>;

/// Core Audio Format files, chunk by chunk.
namespace caf {

inline Data file(const Data &chunks) { return "caff" + bytes({0, 1, 0, 0}) + chunks; }

inline Data chunk(const std::string &type, const Data &data, std::optional<std::uint64_t> statedSize = {})
{
  return type + be64(statedSize.value_or(data.size())) + data;
}

/// The two sizes are zero for a format with a variable rate.
inline Data description(double sampleRate, std::uint32_t bytesPerPacket = 0, std::uint32_t framesPerPacket = 0)
{
  return chunk("desc", be64(bitsOf(sampleRate)) + "alac" + be32(0) + be32(bytesPerPacket) + be32(framesPerPacket) + be32(1) + be32(16));
}

inline Data info(const Pairs &values)
{
  Data strings;
  for(const auto &[name, value] : values)
    strings += name + '\0' + value + '\0';
  return chunk("info", be32(values.size()) + strings);
}

inline Data packetTable(std::uint64_t validFrames) { return chunk("pakt", be64(100) + be64(validFrames) + zeros(8) + media(16)); }

inline Data audio(std::size_t size, bool unknownSize = false)
{
  return chunk("data", zeros(4) + media(size), unknownSize ? std::optional<std::uint64_t>(UINT64_MAX) : std::nullopt);
}

}  // namespace caf

/// Flash Video files, tag by tag, and values of AMF 0.
namespace flv {

inline Data file(const std::vector<Data> &tags)
{
  Data out = "FLV" + bytes({1, 5}) + be32(9) + be32(0);
  for(const Data &tag : tags)
    out += tag + be32(tag.size());
  return out;
}

inline Data tag(unsigned type, const Data &data) { return byte(type) + be24(data.size()) + zeros(7) + data; }

inline Data number(double value) { return zeros(1) + be64(bitsOf(value)); }
inline Data boolean(bool value) { return bytes({1, value ? 1U : 0U}); }
inline Data string(const std::string &value) { return byte(2) + be16(value.size()) + value; }

inline Data strictArray(const std::vector<Data> &values)
{
  Data out = byte(0x0A) + be32(values.size());
  for(const Data &value : values)
    out += value;
  return out;
}

inline Data properties(const Pairs &values)
{
  Data out;
  for(const auto &[name, value] : values)
    out += be16(name.size()) + name + value;
  return out + bytes({0, 0, 9});
}

inline Data object(const Pairs &values) { return byte(3) + properties(values); }
inline Data array(const Pairs &values) { return byte(8) + be32(values.size()) + properties(values); }
inline Data onMetaData(const Data &value) { return tag(18, string("onMetaData") + value); }

}  // namespace flv

/// RealMedia files, chunk by chunk.
namespace realmedia {

inline Data chunk(const std::string &id, const Data &data) { return id + be32(10 + data.size()) + zeros(2) + data; }

inline Data file(const Data &chunks, std::size_t mediaSize = 2000)
{
  return chunk(".RMF", be32(0) + be32(3)) + chunks + chunk("DATA", zeros(8) + media(mediaSize));
}

inline Data properties(std::uint32_t durationMs)
{
  return chunk("PROP", be32(8000) + be32(8000) + be32(1024) + be32(20) + be32(300) + be32(durationMs) + zeros(12) + be16(1) + be16(3));
}

inline Data content(const std::vector<Data> &strings)
{
  Data out;
  for(const Data &string : strings)
    out += be16(string.size()) + string;
  return chunk("CONT", out);
}

}  // namespace realmedia

/// OpenMG audio files.
namespace oma {

enum Codec { Atrac3 = 0, Atrac3Plus = 1, Mp3 = 3, Lpcm = 4 };

inline Data header(Codec codec, std::uint32_t parameters)
{
  return "EA3" + bytes({1, 0, 96, 0xFF, 0xFF}) + zeros(24) + byte(codec) + be24(parameters) + zeros(60);
}

/// The parameters of ATRAC3 with frames of \p frameSize bytes at a rate, of which 1 is 44.1 kHz.
inline std::uint32_t parameters(std::uint32_t frameSize, std::uint32_t rate = 1) { return rate << 13 | frameSize / 8; }

}  // namespace oma

/// Standard MIDI Files.
namespace midi {

inline Data chunk(const std::string &type, const Data &data) { return type + be32(data.size()) + data; }

inline Data file(unsigned format, const std::vector<Data> &tracks, unsigned division = 480)
{
  Data out = chunk("MThd", be16(format) + be16(tracks.size()) + be16(division));
  for(const Data &track : tracks)
    out += chunk("MTrk", track);
  return out;
}

inline Data number(std::uint32_t value)
{
  Data out(1, static_cast<char>(value & 0x7F));
  while(value >>= 7)
    out.insert(out.begin(), static_cast<char>(0x80 | (value & 0x7F)));
  return out;
}

inline Data event(std::uint32_t delta, std::initializer_list<unsigned> data) { return number(delta) + bytes(data); }

inline Data meta(std::uint32_t delta, unsigned type, const Data &data)
{
  return number(delta) + bytes({0xFF, type}) + number(static_cast<std::uint32_t>(data.size())) + data;
}

inline Data end(std::uint32_t delta = 0) { return meta(delta, 0x2F, {}); }
inline Data tempo(std::uint32_t delta, std::uint32_t microsecondsPerQuarter) { return meta(delta, 0x51, be24(microsecondsPerQuarter)); }

}  // namespace midi

}  // namespace build

#endif
