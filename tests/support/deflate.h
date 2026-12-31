// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_DEFLATE_H
#define TAGCOMP_TESTS_SUPPORT_DEFLATE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "support/bytes.h"

/// Compressed data, block by block, as no real program would write them: each kind of block and code is there when a test needs it.
namespace build::deflate {

/// A byte, or the \p length bytes that were \p distance bytes ago.
struct Item {
  Item(char byte) : literal(static_cast<unsigned char>(byte)) {}
  Item(unsigned length_, unsigned distance_) : length(length_), distance(distance_) {}

  unsigned literal = 0;
  unsigned length = 0;
  unsigned distance = 0;
};

using Items = std::vector<Item>;
/// How many bits the code of each symbol takes.
using Lengths = std::vector<unsigned>;

inline Items literals(const Data &data) { return {data.begin(), data.end()}; }

class Writer {
public:
  /// The \p count lowest bits of \p value, the lowest first.
  Writer &bits(std::uint32_t value, unsigned count)
  {
    for(unsigned i = 0; i < count; ++i, ++used_) {
      if(used_ % 8 == 0)
        out_ += '\0';
      out_.back() = static_cast<char>(static_cast<unsigned char>(out_.back()) | (value >> i & 1) << (used_ % 8));
    }
    return *this;
  }

  Writer &stored(const Data &data, bool isLast = false)
  {
    bits(isLast ? 1 : 0, 1).bits(0, 2);
    used_ = out_.size() * 8;
    out_ += le16(data.size()) + le16(~data.size() & 0xFFFF) + data;
    used_ = out_.size() * 8;
    return *this;
  }

  /// A block with the codes everybody knows.
  Writer &fixed(const Items &items, bool isLast = false)
  {
    Lengths lengths(144, 8);
    lengths.resize(256, 9);
    lengths.resize(280, 7);
    lengths.resize(288, 8);
    return bits(isLast ? 1 : 0, 1).bits(1, 2).coded(items, lengths, Lengths(30, 5));
  }

  /// A block with codes of its own, whose lengths are in front of them.
  Writer &dynamic(const Items &items, const Lengths &literalLengths, const Lengths &distanceLengths, bool isLast = false)
  {
    bits(isLast ? 1 : 0, 1).bits(2, 2);
    bits(static_cast<std::uint32_t>(literalLengths.size() - 257), 5).bits(static_cast<std::uint32_t>(distanceLengths.size() - 1), 5).bits(15, 4);
    // 13 symbols with 4 bits and 6 with 5 make a whole set of codes, stated in the order that deflate has for them.
    constexpr unsigned ORDER[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Lengths lengthLengths(13, 4);
    lengthLengths.resize(19, 5);
    for(const unsigned symbol : ORDER)
      bits(lengthLengths[symbol], 3);
    const std::vector<std::uint32_t> codes = codesOf(lengthLengths);
    Lengths all = literalLengths;
    all.insert(all.end(), distanceLengths.begin(), distanceLengths.end());
    for(std::size_t i = 0; i < all.size();) {
      std::size_t same = 1;
      while(i + same < all.size() && all[i + same] == all[i])
        ++same;
      const auto symbol = [&](unsigned value) { code(codes[value], lengthLengths[value]); };
      if(all[i] == 0 && same >= 11) {
        same = std::min<std::size_t>(same, 138);
        symbol(18);
        bits(static_cast<std::uint32_t>(same - 11), 7);
      }
      else if(all[i] == 0 && same >= 3) {
        symbol(17);
        bits(static_cast<std::uint32_t>(same - 3), 3);
      }
      else if(same >= 4) {
        same = std::min<std::size_t>(same, 7);
        symbol(all[i]);
        symbol(16);
        bits(static_cast<std::uint32_t>(same - 4), 2);
      }
      else {
        same = 1;
        symbol(all[i]);
      }
      i += same;
    }
    return coded(items, literalLengths, distanceLengths);
  }

  const Data &data() const { return out_; }

private:
  /// The codes for symbols with these lengths, each to be written from its highest bit on.
  static std::vector<std::uint32_t> codesOf(const Lengths &lengths)
  {
    std::vector<std::uint32_t> codes(lengths.size());
    std::uint32_t next = 0;
    for(unsigned length = 1; length <= 15; ++length, next <<= 1) {
      for(std::size_t symbol = 0; symbol < lengths.size(); ++symbol) {
        if(lengths[symbol] == length)
          codes[symbol] = next++;
      }
    }
    return codes;
  }

  void code(std::uint32_t code, unsigned length)
  {
    for(unsigned i = length; i > 0; --i)
      bits(code >> (i - 1) & 1, 1);
  }

  /// The symbol of a length or a distance and the bits behind it. The symbols count \p shared numbers for each number of these bits.
  static void split(unsigned value, unsigned shared, unsigned &symbol, unsigned &extra, unsigned &extraBits)
  {
    extraBits = 0;
    while(value >> extraBits >= 2 * shared)
      ++extraBits;
    symbol = extraBits * shared + (value >> extraBits);
    extra = value & ((1U << extraBits) - 1);
  }

  Writer &coded(const Items &items, const Lengths &literalLengths, const Lengths &distanceLengths)
  {
    const std::vector<std::uint32_t> literalCodes = codesOf(literalLengths);
    const std::vector<std::uint32_t> distanceCodes = codesOf(distanceLengths);
    const auto literal = [&](unsigned symbol) { code(literalCodes[symbol], literalLengths[symbol]); };
    for(const Item &item : items) {
      if(item.length == 0) {
        literal(item.literal);
        continue;
      }
      unsigned symbol = 0, extra = 0, extraBits = 0;
      split(item.length - 3, 4, symbol, extra, extraBits);
      // The longest one has a symbol for itself.
      literal(item.length == 258 ? 285 : 257 + symbol);
      if(item.length != 258)
        bits(extra, extraBits);
      split(item.distance - 1, 2, symbol, extra, extraBits);
      code(distanceCodes[symbol], distanceLengths[symbol]);
      bits(extra, extraBits);
    }
    literal(256);
    return *this;
  }

  Data out_;
  std::size_t used_ = 0;
};

/// Everything in blocks that are not compressed.
inline Data stored(const Data &data, std::size_t blockSize = 65535)
{
  Writer out;
  for(std::size_t i = 0; i + blockSize < data.size(); i += blockSize)
    out.stored(data.substr(i, blockSize));
  return out.stored(data.substr((data.size() - (data.empty() ? 0 : 1)) / blockSize * blockSize), true).data();
}

/// A gzip file around compressed data, whose check nothing looks at. The flags say which of the \p fields are there.
inline Data gzip(const Data &compressed, unsigned flags = 0, const Data &fields = {})
{
  return bytes({0x1F, 0x8B, 8, flags, 0, 0, 0, 0, 0, 3}) + fields + compressed + zeros(8);
}

inline Data zlib(const Data &compressed) { return bytes({0x78, 0x9C}) + compressed + zeros(4); }

}  // namespace build::deflate

#endif
