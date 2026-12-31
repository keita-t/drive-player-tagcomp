// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_OMA_H
#define TAGCOMP_TESTS_SUPPORT_OMA_H

#include <cstdint>

#include "support/bytes.h"

/// OpenMG audio files.
namespace build::oma {

enum Codec { Atrac3 = 0, Atrac3Plus = 1, Mp3 = 3, Lpcm = 4 };

inline Data header(Codec codec, std::uint32_t parameters)
{
  return "EA3" + bytes({1, 0, 96, 0xFF, 0xFF}) + zeros(24) + byte(codec) + be24(parameters) + zeros(60);
}

/// The parameters of ATRAC3 with frames of \p frameSize bytes at a rate, of which 1 is 44.1 kHz.
inline std::uint32_t parameters(std::uint32_t frameSize, std::uint32_t rate = 1) { return rate << 13 | frameSize / 8; }

}  // namespace build::oma

#endif
