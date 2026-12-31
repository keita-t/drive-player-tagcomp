// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_REALMEDIA_H
#define TAGCOMP_TESTS_SUPPORT_REALMEDIA_H

#include <cstdint>
#include <string>
#include <vector>

#include "support/bytes.h"

/// RealMedia files, chunk by chunk.
namespace build::realmedia {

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

}  // namespace build::realmedia

#endif
