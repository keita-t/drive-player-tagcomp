// SPDX-License-Identifier: Apache-2.0
#include "core/inflate.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "core/text.h"

namespace tagcomp {

namespace {

// How far back a repetition can reach.
constexpr std::size_t WINDOW_SIZE = 32768;

// The file is read in pieces, each twice as large as the one before. The first is enough to see what is in it, and a large file does not
// take many.
constexpr std::uint64_t FIRST_PIECE_SIZE = 1024;
constexpr std::uint64_t LARGEST_PIECE_SIZE = 1024 * 1024;

// How much compressed data is read of a file, whatever it gives. Files that are worth a tag have a few MiB at most.
constexpr std::uint64_t MAX_COMPRESSED_SIZE = 32 * 1024 * 1024;

// Every block takes the time to set its codes up, whatever it stands for. Real ones stand for hundreds of bytes at least, but for the last
// one and those where a writer wants all before them to be readable. So only a few can be smaller than this.
constexpr std::uint64_t SMALL_BLOCK_SIZE = 64;
constexpr int MAX_SMALL_BLOCKS = 4096;

enum BlockType { StoredBlock = 0, FixedCodes = 1, CodesInFile = 2 };

constexpr std::uint32_t END_OF_BLOCK = 256;
constexpr std::uint32_t FIRST_LENGTH = 257;

/// What a symbol stands for: a number that is at least \c base, with more bits of it behind the symbol.
struct Range {
  std::uint16_t base;
  std::uint8_t bits;
};

constexpr Range LENGTHS[] = {
  {3, 0}, {4, 0}, {5, 0}, {6, 0}, {7, 0}, {8, 0}, {9, 0}, {10, 0}, {11, 1}, {13, 1}, {15, 1}, {17, 1}, {19, 2}, {23, 2}, {27, 2},
  {31, 2}, {35, 3}, {43, 3}, {51, 3}, {59, 3}, {67, 4}, {83, 4}, {99, 4}, {115, 4}, {131, 5}, {163, 5}, {195, 5}, {227, 5}, {258, 0},
};

constexpr Range DISTANCES[] = {
  {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 1}, {7, 1}, {9, 2}, {13, 2}, {17, 3}, {25, 3},
  {33, 4}, {49, 4}, {65, 5}, {97, 5}, {129, 6}, {193, 6}, {257, 7}, {385, 7}, {513, 8}, {769, 8},
  {1025, 9}, {1537, 9}, {2049, 10}, {3073, 10}, {4097, 11}, {6145, 11}, {8193, 12}, {12289, 12}, {16385, 13}, {24577, 13},
};

// The most symbols a block can have codes for. The last two of each kind do not mean anything.
constexpr std::size_t MAX_LITERALS = 288;
constexpr std::size_t MAX_DISTANCES = 32;

/// The lowest \p count bits of \p value, 16 at most, in reverse order.
constexpr std::uint32_t reversed(std::uint32_t value, std::size_t count)
{
  value = (value & 0x5555) << 1 | (value >> 1 & 0x5555);
  value = (value & 0x3333) << 2 | (value >> 2 & 0x3333);
  value = (value & 0x0F0F) << 4 | (value >> 4 & 0x0F0F);
  value = (value & 0x00FF) << 8 | (value >> 8 & 0x00FF);
  return value >> (16 - count);
}

}  // namespace

bool PrefixCodes::assign(const std::uint8_t *lengths, std::size_t count)
{
  counts_.fill(0);
  for(std::size_t symbol = 0; symbol < count; ++symbol)
    ++counts_[lengths[symbol]];
  counts_[0] = 0;

  // The codes of one length are numbers in a row, in the order of their symbols. Those of the next length go on behind them, with a bit more.
  std::array<std::uint32_t, MAX_LENGTH + 1> nextCode {};
  std::array<std::uint16_t, MAX_LENGTH + 1> nextIndex {};
  int room = 1;
  for(std::size_t length = 1; length <= MAX_LENGTH; ++length) {
    // Room that is left over does not matter: a block with a single distance has some.
    room = room * 2 - counts_[length];
    if(room < 0)
      return false;
    nextCode[length] = (nextCode[length - 1] + counts_[length - 1]) << 1;
    nextIndex[length] = static_cast<std::uint16_t>(nextIndex[length - 1] + counts_[length - 1]);
  }

  short_.fill({0, 0});
  for(std::size_t symbol = 0; symbol < count; ++symbol) {
    const std::size_t length = lengths[symbol];
    if(length == 0)
      continue;
    symbols_[nextIndex[length]++] = static_cast<std::uint16_t>(symbol);
    const std::uint32_t code = nextCode[length]++;
    if(length > SHORT_LENGTH)
      continue;
    // A code starts with its highest bit, and any bits can follow it.
    for(std::size_t i = reversed(code, length); i < short_.size(); i += std::size_t {1} << length)
      short_[i] = {static_cast<std::uint16_t>(symbol), static_cast<std::uint16_t>(length)};
  }
  return true;
}

PrefixCodes::Match PrefixCodes::find(std::uint32_t bits) const
{
  if(const Match match = short_[bits & (short_.size() - 1)]; match.length > 0)
    return match;
  // The first code of each length, and the index of its symbol.
  std::uint32_t first = 0;
  std::uint32_t index = 0;
  std::uint32_t code = 0;
  for(std::uint16_t length = 1; length <= MAX_LENGTH; ++length) {
    code = code << 1 | (bits >> (length - 1) & 1);
    first <<= 1;
    const std::uint32_t count = counts_[length];
    if(code - first < count)
      return {symbols_[index + (code - first)], length};
    first += count;
    index += count;
  }
  return {0, 0};
}

Inflater::Inflater(Reader &in, std::uint64_t offset) :
  in_(in),
  position_(std::min(offset, in.size())),
  end_(position_ + std::min(in.size() - position_, MAX_COMPRESSED_SIZE)),
  pieceSize_(FIRST_PIECE_SIZE),
  window_(WINDOW_SIZE)
{
}

Bytes Inflater::read(std::size_t length)
{
  Bytes out;
  advance(length, &out);
  return out;
}

/// Goes on by \p length bytes and adds them to \p out, unless that is null. Returns how many there were.
std::uint64_t Inflater::advance(std::uint64_t length, Bytes *out)
{
  const std::uint64_t start = produced_;
  while(state_ != State::Ended && produced_ - start < length) {
    if(state_ == State::BetweenBlocks) {
      state_ = startBlock();
    }
    else if(state_ == State::InStored) {
      const auto byte = left_ > 0 ? take(8) : std::nullopt;
      if(byte) {
        put(static_cast<std::uint8_t>(*byte), out);
        --left_;
      }
      else {
        state_ = left_ > 0 ? State::Ended : endBlock();
      }
    }
    else if(left_ > 0) {
      put(window_[(produced_ - distance_) % WINDOW_SIZE], out);
      --left_;
    }
    else {
      const auto symbol = symbolOf(literals_);
      if(symbol && *symbol < END_OF_BLOCK)
        put(static_cast<std::uint8_t>(*symbol), out);
      else if(symbol && *symbol == END_OF_BLOCK)
        state_ = endBlock();
      else if(!symbol || !startRepetition(*symbol))
        state_ = State::Ended;
    }
  }
  return produced_ - start;
}

void Inflater::put(std::uint8_t byte, Bytes *out)
{
  window_[produced_ % WINDOW_SIZE] = byte;
  ++produced_;
  if(out)
    out->push_back(byte);
}

Inflater::State Inflater::startBlock()
{
  const auto header = take(3);
  if(!header)
    return State::Ended;
  isLastBlock_ = *header & 1;
  blockStart_ = produced_;
  left_ = 0;
  switch(*header >> 1) {
  case StoredBlock: {
    // It starts at a whole byte, with its size and the same number with all bits turned over.
    take(bitCount_ % 8);
    const auto size = take(16);
    const auto check = size ? take(16) : std::nullopt;
    if(!check || (*size ^ *check) != 0xFFFF)
      return State::Ended;
    left_ = *size;
    return State::InStored;
  }
  case FixedCodes: {
    if(hasFixedCodes_)
      return State::InCompressed;
    hasFixedCodes_ = true;
    std::array<std::uint8_t, MAX_LITERALS> lengths {};
    std::fill_n(lengths.begin(), 144, std::uint8_t {8});
    std::fill_n(lengths.begin() + 144, 112, std::uint8_t {9});
    std::fill_n(lengths.begin() + 256, 24, std::uint8_t {7});
    std::fill_n(lengths.begin() + 280, 8, std::uint8_t {8});
    literals_.assign(lengths.data(), lengths.size());
    std::fill_n(lengths.begin(), MAX_DISTANCES, std::uint8_t {5});
    distances_.assign(lengths.data(), MAX_DISTANCES);
    return State::InCompressed;
  }
  case CodesInFile:
    hasFixedCodes_ = false;
    return readCodes() ? State::InCompressed : State::Ended;
  default: return State::Ended;
  }
}

Inflater::State Inflater::endBlock()
{
  if(produced_ - blockStart_ < SMALL_BLOCK_SIZE && ++smallBlocks_ > MAX_SMALL_BLOCKS)
    return State::Ended;
  return isLastBlock_ ? State::Ended : State::BetweenBlocks;
}

/// Reads the codes at the start of a block. Their lengths are compressed themselves, with codes whose lengths come first.
bool Inflater::readCodes()
{
  constexpr std::uint8_t ORDER[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  const auto literalCount = take(5);
  const auto distanceCount = take(5);
  const auto lengthCount = take(4);
  if(!lengthCount)
    return false;
  std::array<std::uint8_t, MAX_LITERALS + MAX_DISTANCES> lengths {};
  for(std::size_t i = 0; i < *lengthCount + 4; ++i) {
    const auto length = take(3);
    if(!length)
      return false;
    lengths[ORDER[i]] = static_cast<std::uint8_t>(*length);
  }
  PrefixCodes &codes = distances_;
  if(!codes.assign(lengths.data(), sizeof ORDER))
    return false;

  const std::size_t literals = *literalCount + 257;
  const std::size_t count = literals + *distanceCount + 1;
  lengths.fill(0);
  for(std::size_t i = 0; i < count;) {
    const auto symbol = symbolOf(codes);
    if(!symbol)
      return false;
    if(*symbol < 16) {
      lengths[i++] = static_cast<std::uint8_t>(*symbol);
      continue;
    }
    // The last length again, or zeros.
    const auto repeated = *symbol == 16 ? take(2) : take(*symbol == 17 ? 3 : 7);
    if(!repeated || (*symbol == 16 && i == 0))
      return false;
    const std::size_t times = *repeated + (*symbol == 18 ? 11 : 3);
    if(times > count - i)
      return false;
    if(*symbol == 16)
      std::fill_n(lengths.begin() + static_cast<std::ptrdiff_t>(i), times, lengths[i - 1]);
    i += times;
  }
  return literals_.assign(lengths.data(), literals) && distances_.assign(lengths.data() + literals, count - literals);
}

/// Starts to repeat bytes that were there before. How many tells \p symbol, and how far back they are the one after it.
bool Inflater::startRepetition(std::uint32_t symbol)
{
  const std::uint32_t lengthIndex = symbol - FIRST_LENGTH;
  if(lengthIndex >= std::size(LENGTHS))
    return false;
  const auto moreLength = take(LENGTHS[lengthIndex].bits);
  const auto distanceIndex = symbolOf(distances_);
  if(!moreLength || !distanceIndex || *distanceIndex >= std::size(DISTANCES))
    return false;
  const auto moreDistance = take(DISTANCES[*distanceIndex].bits);
  if(!moreDistance)
    return false;
  left_ = LENGTHS[lengthIndex].base + *moreLength;
  distance_ = DISTANCES[*distanceIndex].base + *moreDistance;
  return distance_ <= produced_;
}

std::optional<std::uint32_t> Inflater::symbolOf(const PrefixCodes &codes)
{
  // The last code of the data can be shorter than this.
  fill(PrefixCodes::MAX_LENGTH);
  const PrefixCodes::Match match = codes.find(static_cast<std::uint32_t>(bits_));
  if(match.length == 0 || match.length > bitCount_)
    return std::nullopt;
  bits_ >>= match.length;
  bitCount_ -= match.length;
  return match.symbol;
}

/// The next \p count bits, 16 at most, as a number.
std::optional<std::uint32_t> Inflater::take(int count)
{
  if(!fill(count))
    return std::nullopt;
  const auto value = static_cast<std::uint32_t>(bits_ & ((std::uint64_t {1} << count) - 1));
  bits_ >>= count;
  bitCount_ -= count;
  return value;
}

/// Gets at least \p count bits ready. Returns false if there are no more in the file.
bool Inflater::fill(int count)
{
  while(bitCount_ < count) {
    if(used_ == piece_.size() && !nextPiece())
      return false;
    bits_ |= std::uint64_t {piece_[used_]} << bitCount_;
    ++used_;
    bitCount_ += 8;
  }
  return true;
}

bool Inflater::nextPiece()
{
  const std::uint64_t size = std::min(pieceSize_, end_ - position_);
  auto piece = size > 0 ? in_.readOnce(position_, static_cast<std::size_t>(size)) : std::nullopt;
  if(!piece) {
    end_ = position_;
    return false;
  }
  piece_ = std::move(*piece);
  used_ = 0;
  position_ += size;
  pieceSize_ = std::min(pieceSize_ * 2, LARGEST_PIECE_SIZE);
  return true;
}

std::optional<std::uint64_t> gzipData(Reader &in)
{
  // A magic, the kind of compression, flags, a time and two bytes about the writer.
  constexpr std::uint64_t HEADER_SIZE = 10;
  enum Flag { HeaderCheck = 0x02, Extra = 0x04, Name = 0x08, Comment = 0x10 };
  constexpr std::uint8_t DEFLATE = 8;
  // Names have a few dozen characters. They end with a zero.
  constexpr std::uint64_t NAME_PART_SIZE = 256;
  constexpr int MAX_NAME_PARTS = 16;

  const auto header = in.read(0, HEADER_SIZE);
  if(!header || !ByteView(*header).contains("\x1F\x8B") || (*header)[2] != DEFLATE)
    return std::nullopt;
  const unsigned flags = (*header)[3];
  std::uint64_t position = HEADER_SIZE;
  if(flags & Extra) {
    const auto size = in.read(position, 2);
    if(!size)
      return std::nullopt;
    position += 2 + std::uint64_t {ByteView(*size).le16(0)};
  }
  for(const unsigned flag : {Name, Comment}) {
    bool isWhole = !(flags & flag);
    for(int i = 0; i < MAX_NAME_PARTS && !isWhole; ++i) {
      const std::uint64_t rest = in.size() - std::min(position, in.size());
      const auto part = in.read(position, static_cast<std::size_t>(std::min(rest, NAME_PART_SIZE)));
      if(!part || part->empty())
        return std::nullopt;
      const std::size_t length = untilNul(*part).size();
      isWhole = length < part->size();
      position += length + (isWhole ? 1 : 0);
    }
    if(!isWhole)
      return std::nullopt;
  }
  return flags & HeaderCheck ? position + 2 : position;
}

std::optional<std::uint64_t> zlibData(Reader &in, std::uint64_t offset)
{
  // The kind of compression, and flags that make both bytes a multiple of 31. One of them is for data that need a dictionary.
  const auto header = in.read(offset, 2);
  if(!header || ((*header)[0] & 0x0F) != 8 || ByteView(*header).be16(0) % 31 != 0 || (*header)[1] & 0x20)
    return std::nullopt;
  return offset + 2;
}

}  // namespace tagcomp
