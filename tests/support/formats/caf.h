// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_CAF_H
#define TAGCOMP_TESTS_SUPPORT_CAF_H

#include <cstdint>
#include <optional>
#include <string>

#include "support/bytes.h"

/// Core Audio Format files, chunk by chunk.
namespace build::caf {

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

}  // namespace build::caf

#endif
