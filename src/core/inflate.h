// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_INFLATE_H
#define TAGCOMP_SRC_INFLATE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/bytes.h"
#include "core/reader.h"

namespace tagcomp {

/// The codes that symbols have in compressed data, which are defined by how many bits each of them takes.
class PrefixCodes {
public:
  static constexpr int MAX_LENGTH = 15;
  static constexpr std::size_t MAX_SYMBOLS = 288;

  /// A symbol and how many bits its code has, which are none if there is no such code.
  struct Match {
    std::uint16_t symbol;
    std::uint16_t length;
  };

  /// Takes the lengths of the codes of \p count symbols, zero for one that has none. Returns false if there is no room for that many
  /// codes of these lengths.
  bool assign(const std::uint8_t *lengths, std::size_t count);

  /// The symbol whose code \p bits start with, the first bit lowest.
  Match find(std::uint32_t bits) const;

private:
  // Codes of up to so many bits, which nearly all are that occur, are looked up at once.
  static constexpr std::size_t SHORT_LENGTH = 9;

  std::array<Match, std::size_t {1} << SHORT_LENGTH> short_ {};
  // How many codes there are of every length, and the symbols in the order of their codes.
  std::array<std::uint16_t, MAX_LENGTH + 1> counts_ {};
  std::array<std::uint16_t, MAX_SYMBOLS> symbols_ {};
};

/// Undoes the compression "deflate" (RFC 1951), which is what gzip and zlib files have inside.
///
/// Only as much of the file is read as it takes for the bytes that are asked for. None of them are kept but the last 32 KiB, which what
/// follows can repeat.
class Inflater {
public:
  /// Starts with the compressed data at \p offset of the file.
  Inflater(Reader &in, std::uint64_t offset);

  /// The next \p length bytes, or fewer if the data end before, are damaged or cannot be had.
  Bytes read(std::size_t length);

  /// Passes over the next \p length bytes. Returns false if there are not as many.
  bool skip(std::uint64_t length) { return advance(length, nullptr) == length; }

private:
  enum class State { BetweenBlocks, InStored, InCompressed, Ended };

  std::uint64_t advance(std::uint64_t length, Bytes *out);
  void put(std::uint8_t byte, Bytes *out);
  State startBlock();
  State endBlock();
  bool readCodes();
  bool startRepetition(std::uint32_t symbol);
  std::optional<std::uint32_t> symbolOf(const PrefixCodes &codes);
  std::optional<std::uint32_t> take(int count);
  bool fill(int count);
  bool nextPiece();

  Reader &in_;
  // The piece of the file that is at hand and how much of it was used, and where the next one starts and how large it will be.
  Bytes piece_;
  std::size_t used_ = 0;
  std::uint64_t position_;
  std::uint64_t end_;
  std::uint64_t pieceSize_;
  // The bits that come next, the first one lowest.
  std::uint64_t bits_ = 0;
  int bitCount_ = 0;

  State state_ = State::BetweenBlocks;
  bool isLastBlock_ = false;
  std::uint64_t blockStart_ = 0;
  int smallBlocks_ = 0;
  PrefixCodes literals_;
  PrefixCodes distances_;
  // Whether these are the codes that need not be in the file, which the next block may have as well.
  bool hasFixedCodes_ = false;
  // How much is left of a stored block or of a repetition, and how far back the latter reaches.
  std::uint32_t left_ = 0;
  std::uint32_t distance_ = 0;

  // How many bytes there were so far, and the last of them, each at the remainder of its number.
  std::uint64_t produced_ = 0;
  Bytes window_;
};

/// Where the compressed data of the file start, or nothing if it is no gzip file (RFC 1952).
std::optional<std::uint64_t> gzipData(Reader &in);

/// Where the compressed data start that are at \p offset in the form of zlib (RFC 1950), or nothing if there are none.
std::optional<std::uint64_t> zlibData(Reader &in, std::uint64_t offset);

}  // namespace tagcomp

#endif
