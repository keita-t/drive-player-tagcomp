// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_GYM_H
#define TAGCOMP_TESTS_SUPPORT_GYM_H

#include <cstdint>
#include <string>
#include <vector>

#include "support/bytes.h"

/// GYM files.
namespace build::gym {

/// The texts are the song, the game, the copyright, the emulator, the dumper and a comment.
inline Data file(const std::vector<std::string> &texts, const Data &log, std::uint32_t decompressedSize = 0)
{
  Data header = "GYMX";
  for(std::size_t i = 0; i < 6; ++i) {
    Data text = i < texts.size() ? texts[i] : Data();
    text.resize(i < 5 ? 32 : 256);
    header += text;
  }
  return header + le32(0) + le32(decompressedSize) + log;
}

/// \p count pictures in which a few registers are written.
inline Data pictures(std::size_t count)
{
  Data out;
  for(std::size_t i = 0; i < count; ++i)
    out += bytes({1, 0x28, 0, 2, 0, 0, 3, 0, 0});
  return out;
}

}  // namespace build::gym

#endif
