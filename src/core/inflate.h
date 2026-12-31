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
  // How many codes there are of every length, the first of them and the index of its symbol, and the symbols in the order of their codes.
  std::array<std::uint16_t, MAX_LENGTH + 1> counts_ {};
  std::array<std::uint32_t, MAX_LENGTH + 1> firstCode_ {};
  std::array<std::uint16_t, MAX_LENGTH + 1> firstIndex_ {};
  std::array<std::uint16_t, MAX_SYMBOLS> symbols_ {};
};

/// Undoes the compression "deflate" (RFC 1951), which is what gzip and zlib files have inside.
///
/// Only as much of the file is read as it takes for the bytes that are asked for. None of them are kept but the last 32 KiB, which what
/// follows can repeat.
class Inflater {
public:
  /// What compressed data are wrapped in.
  enum class Form {
    Zlib,  ///< RFC 1950
    Gzip,  ///< RFC 1952: any number of members, whose data follow each other
  };

  // How much of a file is read, whatever it gives. Files that are worth a tag have a few MiB at most.
  static constexpr std::uint64_t MAX_COMPRESSED_SIZE = 32 * 1024 * 1024;

  /// Starts with what is at \p offset of the file. There are no bytes if that is not of \p form. The data end where \p maxSize bytes of
  /// the file have been read.
  Inflater(Reader &in, std::uint64_t offset, Form form, std::uint64_t maxSize = MAX_COMPRESSED_SIZE);

  /// The next \p length bytes, or fewer if the data end before, are damaged or cannot be had.
  Bytes read(std::size_t length);

  /// Passes over the next \p length bytes. Returns false if there are not as many.
  bool skip(std::uint64_t length) { return advance(length, nullptr) == length; }

private:
  enum class State { BeforeMember, BetweenBlocks, InStored, InCompressed, Ended };

  std::uint64_t advance(std::uint64_t length, Bytes *out);
  void put(std::uint8_t byte, Bytes *out);
  State startMember();
  State startBlock();
  State endBlock();
  bool readCodes();
  bool startRepetition(std::uint32_t symbol);
  std::optional<std::uint32_t> symbolOf(const PrefixCodes &codes);
  std::optional<std::uint32_t> take(int count);
  bool fill(int count);
  bool nextPiece();
  void passOver(std::uint64_t count);

  Reader &in_;
  // The piece of the file that is at hand and how much of it was used, where the next one starts, how large it will be, and how much may
  // still be read.
  Bytes piece_;
  std::size_t used_ = 0;
  std::uint64_t position_;
  std::uint64_t pieceSize_;
  std::uint64_t remaining_;
  // The bits that come next, the first one lowest.
  std::uint64_t bits_ = 0;
  int bitCount_ = 0;

  const Form form_;
  State state_ = State::BeforeMember;
  std::uint64_t memberStart_ = 0;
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

}  // namespace tagcomp

#endif
