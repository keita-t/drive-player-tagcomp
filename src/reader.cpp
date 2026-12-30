// SPDX-License-Identifier: LGPL-2.1-only
#include "reader.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

namespace tagcomp {

Reader::Reader(Source &source, const Options &options) :
  source_(source),
  size_(source.size()),
  readSize_(options.readSize),
  maxTextSize_(options.maxTextSize)
{
  // As many texts of the largest size as a file may have, or no limit if there are more bytes in them than can be counted.
  constexpr std::uint64_t LARGEST_TEXTS = 16;
  constexpr std::uint64_t UNLIMITED = std::numeric_limits<std::uint64_t>::max();
  const std::uint64_t largest = options.maxTextSize;
  remainingText_ = largest > UNLIMITED / LARGEST_TEXTS ? UNLIMITED : largest * LARGEST_TEXTS;
}

bool Reader::contains(std::uint64_t offset, std::uint64_t length) const
{
  return offset <= size_ && length <= size_ - offset;
}

std::optional<Bytes> Reader::read(std::uint64_t offset, std::size_t length, bool keep)
{
  if(!contains(offset, length))
    return std::nullopt;

  Bytes out(length);
  const std::uint64_t end = offset + length;
  std::uint64_t position = offset;
  while(position < end) {
    std::uint8_t *const target = out.data() + (position - offset);
    const auto next = held_.upper_bound(position);
    if(next != held_.begin()) {
      const auto &[start, bytes] = *std::prev(next);
      if(position - start < bytes.size()) {
        const auto from = static_cast<std::size_t>(position - start);
        const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(bytes.size() - from, end - position));
        std::copy_n(bytes.data() + from, count, target);
        position += count;
        continue;
      }
    }

    // Nothing is held here. The gap ends where the file does or where bytes are held again.
    const std::uint64_t gapEnd = next == held_.end() ? size_ : next->first;
    const auto needed = static_cast<std::size_t>(std::min(end, gapEnd) - position);
    if(!keep && needed >= readSize_) {
      if(!request(position, target, needed))
        return std::nullopt;
      position += needed;
      continue;
    }
    Bytes bytes(static_cast<std::size_t>(std::min<std::uint64_t>(gapEnd - position, std::max(needed, readSize_))));
    if(!request(position, bytes.data(), bytes.size()))
      return std::nullopt;
    held_.emplace_hint(next, position, std::move(bytes));
  }
  return out;
}

std::optional<Bytes> Reader::readText(std::uint64_t offset, std::uint64_t length)
{
  return takeText(length) ? read(offset, static_cast<std::size_t>(length)) : std::nullopt;
}

bool Reader::takeText(std::uint64_t length)
{
  if(length > maxTextSize_ || length > remainingText_)
    return false;
  remainingText_ -= length;
  return true;
}

bool Reader::request(std::uint64_t offset, std::uint8_t *buffer, std::size_t length)
{
  if(!failed_ && !source_.read(offset, buffer, length))
    failed_ = true;
  return !failed_;
}

}  // namespace tagcomp
