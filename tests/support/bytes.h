// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_BYTES_H
#define TAGCOMP_TESTS_SUPPORT_BYTES_H

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// Puts files together. Bytes are strings here, because those can be added.
namespace build {

using Data = std::string;
using Pairs = std::vector<std::pair<std::string, std::string>>;

inline Data big(std::uint64_t value, int length)
{
  Data out;
  for(int i = length - 1; i >= 0; --i)
    out += static_cast<char>(value >> (8 * i) & 0xFF);
  return out;
}

inline Data little(std::uint64_t value, int length)
{
  Data out;
  for(int i = 0; i < length; ++i)
    out += static_cast<char>(value >> (8 * i) & 0xFF);
  return out;
}

inline Data be16(std::uint64_t value) { return big(value, 2); }
inline Data be24(std::uint64_t value) { return big(value, 3); }
inline Data be32(std::uint64_t value) { return big(value, 4); }
inline Data be64(std::uint64_t value) { return big(value, 8); }
inline Data le16(std::uint64_t value) { return little(value, 2); }
inline Data le32(std::uint64_t value) { return little(value, 4); }
inline Data le64(std::uint64_t value) { return little(value, 8); }

inline Data byte(unsigned value) { return Data(1, static_cast<char>(value)); }

inline Data bytes(std::initializer_list<unsigned> values)
{
  Data out;
  for(const unsigned value : values)
    out += static_cast<char>(value);
  return out;
}

inline Data zeros(std::size_t count) { return Data(count, '\0'); }

/// \p count bytes that stand for media, which nothing looks at.
inline Data media(std::size_t count)
{
  Data out(count, '\0');
  for(std::size_t i = 0; i < count; ++i)
    out[i] = static_cast<char>(i % 251);
  return out;
}

inline std::uint64_t bitsOf(double value)
{
  std::uint64_t bits;
  std::memcpy(&bits, &value, sizeof bits);
  return bits;
}

inline std::uint32_t bitsOf(float value)
{
  std::uint32_t bits;
  std::memcpy(&bits, &value, sizeof bits);
  return bits;
}

/// \p text, which is UTF-8, in UTF-16 without a byte-order mark.
inline Data utf16(std::string_view text, bool bigEndian)
{
  Data out;
  const auto unit = [&](std::uint32_t value) { out += bigEndian ? be16(value) : le16(value); };
  for(std::size_t i = 0; i < text.size();) {
    const auto at = [&](std::size_t offset) { return static_cast<std::uint32_t>(static_cast<unsigned char>(text[i + offset])); };
    const std::uint32_t first = at(0);
    if(first < 0x80) {
      unit(first);
      i += 1;
    }
    else if(first < 0xE0) {
      unit((first & 0x1F) << 6 | (at(1) & 0x3F));
      i += 2;
    }
    else if(first < 0xF0) {
      unit((first & 0x0F) << 12 | (at(1) & 0x3F) << 6 | (at(2) & 0x3F));
      i += 3;
    }
    else {
      const std::uint32_t character = (first & 0x07) << 18 | (at(1) & 0x3F) << 12 | (at(2) & 0x3F) << 6 | (at(3) & 0x3F);
      unit(0xD800 + ((character - 0x10000) >> 10));
      unit(0xDC00 + ((character - 0x10000) & 0x3FF));
      i += 4;
    }
  }
  return out;
}

inline Data utf16be(std::string_view text) { return utf16(text, true); }
inline Data utf16le(std::string_view text) { return utf16(text, false); }

}  // namespace build

#endif
