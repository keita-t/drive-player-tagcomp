// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_TAK_H
#define TAGCOMP_TESTS_SUPPORT_TAK_H

#include <cstdint>

#include "support/bytes.h"

/// TAK files, block by block.
namespace build::tak {

inline Data block(unsigned type, const Data &data) { return byte(type) + little(data.size(), 3) + data; }

/// The numbers of this block have no whole bytes.
inline Data streamInformation(std::uint64_t samples, std::uint32_t sampleRate)
{
  constexpr std::uint64_t ENCODER = 0x482;
  const std::uint64_t rate = sampleRate - 6000;
  const Data numbers = le64(ENCODER | samples << 14 | rate << 52) + le16(rate >> 12 | 8U << 6);
  return block(1, numbers + media(3));
}

inline Data file(const Data &blocks, const Data &end = {}, std::size_t mediaSize = 1000) { return "tBaK" + blocks + block(0, {}) + media(mediaSize) + end; }

}  // namespace build::tak

#endif
