// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_MIDI_H
#define TAGCOMP_TESTS_SUPPORT_MIDI_H

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

#include "support/bytes.h"

/// Standard MIDI Files.
namespace build::midi {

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

}  // namespace build::midi

#endif
