// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_SRC_BYTES_H
#define TAGCOMP_SRC_BYTES_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>
#include <vector>

namespace tagcomp {

using Bytes = std::vector<std::uint8_t>;

/// Bytes someone else holds. Every accessor is bounds-checked: what lies outside reads as zero or as
/// empty, so a length taken from a damaged file can give a wrong value but never a stray read.
class ByteView {
public:
  static constexpr std::size_t npos = std::numeric_limits<std::size_t>::max();

  constexpr ByteView() = default;
  constexpr ByteView(const std::uint8_t *data, std::size_t size) : data_(data), size_(size) {}
  ByteView(const Bytes &bytes) : data_(bytes.data()), size_(bytes.size()) {}

  constexpr const std::uint8_t *data() const { return data_; }
  constexpr std::size_t size() const { return size_; }
  constexpr bool empty() const { return size_ == 0; }
  constexpr const std::uint8_t *begin() const { return data_; }
  constexpr const std::uint8_t *end() const { return data_ + size_; }

  constexpr std::uint8_t operator[](std::size_t index) const { return index < size_ ? data_[index] : 0; }

  /// Whether \p length bytes at \p offset lie inside.
  constexpr bool has(std::size_t offset, std::size_t length) const
  {
    return offset <= size_ && length <= size_ - offset;
  }

  /// The bytes from \p offset on, at most \p length of them and no more than there are.
  constexpr ByteView sub(std::size_t offset, std::size_t length = npos) const
  {
    if(offset >= size_)
      return {};
    return {data_ + offset, std::min(length, size_ - offset)};
  }

  /// The unsigned big-endian integer of \p length bytes (at most 8) at \p offset.
  constexpr std::uint64_t be(std::size_t offset, std::size_t length) const
  {
    std::uint64_t value = 0;
    if(has(offset, length)) {
      for(std::size_t i = 0; i < length; ++i)
        value = value << 8 | data_[offset + i];
    }
    return value;
  }

  /// The unsigned little-endian integer of \p length bytes (at most 8) at \p offset.
  constexpr std::uint64_t le(std::size_t offset, std::size_t length) const
  {
    std::uint64_t value = 0;
    if(has(offset, length)) {
      for(std::size_t i = length; i > 0; --i)
        value = value << 8 | data_[offset + i - 1];
    }
    return value;
  }

  constexpr std::uint16_t be16(std::size_t offset) const { return static_cast<std::uint16_t>(be(offset, 2)); }
  constexpr std::uint32_t be32(std::size_t offset) const { return static_cast<std::uint32_t>(be(offset, 4)); }
  constexpr std::uint64_t be64(std::size_t offset) const { return be(offset, 8); }
  constexpr std::uint16_t le16(std::size_t offset) const { return static_cast<std::uint16_t>(le(offset, 2)); }
  constexpr std::uint32_t le32(std::size_t offset) const { return static_cast<std::uint32_t>(le(offset, 4)); }
  constexpr std::uint64_t le64(std::size_t offset) const { return le(offset, 8); }

  /// Whether the bytes at \p offset are those of \p text.
  bool contains(std::string_view text, std::size_t offset = 0) const
  {
    return has(offset, text.size()) && std::memcmp(data_ + offset, text.data(), text.size()) == 0;
  }

  std::string_view chars() const { return {reinterpret_cast<const char *>(data_), size_}; }

private:
  const std::uint8_t *data_ = nullptr;
  std::size_t size_ = 0;
};

/// \p a + \p b, or the largest number if that overflows. Offsets are added from sizes a file states.
constexpr std::uint64_t saturatingAdd(std::uint64_t a, std::uint64_t b)
{
  return b > std::numeric_limits<std::uint64_t>::max() - a ? std::numeric_limits<std::uint64_t>::max() : a + b;
}

/// The IEEE 754 double with the bits \p bits.
inline double doubleOf(std::uint64_t bits)
{
  double value;
  static_assert(sizeof value == sizeof bits);
  std::memcpy(&value, &bits, sizeof value);
  return value;
}

/// The IEEE 754 float with the bits \p bits.
inline float floatOf(std::uint32_t bits)
{
  float value;
  static_assert(sizeof value == sizeof bits);
  std::memcpy(&value, &bits, sizeof value);
  return value;
}

}  // namespace tagcomp

#endif
