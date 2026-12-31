// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_VGM_H
#define TAGCOMP_TESTS_SUPPORT_VGM_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "support/bytes.h"

/// VGM files.
namespace build::vgm {

constexpr std::size_t HEADER_SIZE = 64;

/// The strings are those of the tag, in their order.
inline Data gd3(const std::vector<std::string> &strings, std::optional<std::uint32_t> statedSize = {})
{
  Data out;
  for(const std::string &string : strings)
    out += utf16le(string) + zeros(2);
  return "Gd3 " + le32(0x100) + le32(statedSize.value_or(static_cast<std::uint32_t>(out.size()))) + out;
}

/// A log of \p logSize bytes with \p tag behind it.
inline Data file(std::uint32_t samples, const Data &tag, std::size_t logSize = 100)
{
  const std::size_t tagAt = HEADER_SIZE + logSize;
  return "Vgm " + le32(tagAt + tag.size() - 4) + le32(0x150) + zeros(8) + le32(tag.empty() ? 0 : tagAt - 0x14) + le32(samples) + zeros(HEADER_SIZE - 0x1C) + media(logSize) + tag;
}

}  // namespace build::vgm

#endif
