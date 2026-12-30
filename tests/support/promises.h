// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_TESTS_SUPPORT_PROMISES_H
#define TAGCOMP_TESTS_SUPPORT_PROMISES_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <tagcomp/tagcomp.h>

/// What the headers promise of any file, however damaged it is. The fuzzer and the tests with damaged files check it.
namespace promises {

/// Bytes in memory that notice when they are asked for something a source must not be asked for.
class StrictSource final : public tagcomp::Source {
public:
  StrictSource(std::string_view data, std::size_t maxReads) : data_(data), maxReads_(maxReads), seen_(data.size()) {}

  std::uint64_t size() override { return data_.size(); }

  bool read(std::uint64_t offset, void *buffer, std::size_t length) override
  {
    if(offset > data_.size() || length > data_.size() - offset) {
      broken = "a read outside the file";
      return false;
    }
    if(gaveUp_)
      broken = "a read after one that failed";
    if(reads_++ >= maxReads_) {
      gaveUp_ = true;
      return false;
    }
    const auto first = seen_.begin() + static_cast<std::ptrdiff_t>(offset);
    if(!repeats && std::any_of(first, first + static_cast<std::ptrdiff_t>(length), [](bool seen) { return seen; }))
      broken = "a byte that is read twice";
    std::fill_n(first, length, true);
    std::memcpy(buffer, data_.data() + offset, length);
    return true;
  }

  bool gaveUp() const { return gaveUp_; }

  /// Whether bytes may be read again, as they are when a program asks for the same picture again.
  bool repeats = false;
  std::string broken;

private:
  const std::string_view data_;
  const std::size_t maxReads_;
  std::size_t reads_ = 0;
  bool gaveUp_ = false;
  std::vector<bool> seen_;
};

inline bool isUtf8(std::string_view text)
{
  for(std::size_t i = 0; i < text.size();) {
    const auto at = [&](std::size_t offset) -> std::uint32_t { return i + offset < text.size() ? static_cast<unsigned char>(text[i + offset]) : 0U; };
    const std::uint32_t first = at(0);
    const std::size_t length = first < 0x80 ? 1 : first >> 5 == 0x06 ? 2 : first >> 4 == 0x0E ? 3 : first >> 3 == 0x1E ? 4 : 0;
    if(length == 0)
      return false;
    std::uint32_t character = length == 1 ? first : first & (0xFFU >> (length + 1));
    for(std::size_t j = 1; j < length; ++j) {
      if(at(j) >> 6 != 0x02)
        return false;
      character = character << 6 | (at(j) & 0x3F);
    }
    constexpr std::uint32_t SMALLEST[] = {0, 0, 0x80, 0x800, 0x10000};
    if(character < SMALLEST[length] || character > 0x10FFFF || (character >= 0xD800 && character <= 0xDFFF))
      return false;
    i += length;
  }
  return true;
}

/// Reads all there is to read in a file of the bytes \p data, from a source that gives up after \p maxReads. Returns which promise was
/// not kept, or an empty string.
inline std::string broken(std::string_view data, const tagcomp::Options &options = {}, std::size_t maxReads = std::numeric_limits<std::size_t>::max())
{
  StrictSource source(data, maxReads);
  auto file = tagcomp::MediaFile::open(source, options);
  if(!file)
    return source.broken;

  int precedence = 0;
  for(const tagcomp::Tag &tag : file->tags()) {
    if(tag.value.empty())
      return "a tag without a value";
    if(!isUtf8(tag.name) || !isUtf8(tag.value) || !isUtf8(tag.nativeName) || !isUtf8(tag.language))
      return "text that is not UTF-8";
    if(tag.precedence < precedence)
      return "a tag that is not at its place";
    precedence = tag.precedence;
    if(!tag.name.empty() && !file->tags().find(tag.name))
      return "a tag that is not found by its name";
  }
  if(file->duration() && file->duration()->count() <= 0)
    return "a length that is none";

  const std::vector<tagcomp::Picture> pictures = file->pictures();
  source.repeats = true;
  for(const tagcomp::Picture &picture : pictures) {
    if(!isUtf8(picture.mimeType) || !isUtf8(picture.description) || !isUtf8(picture.fileName))
      return "text of a picture that is not UTF-8";
    if(file->readPicture(picture).size() != picture.size && !source.gaveUp())
      return "a picture that is not of its size";
  }
  if((file->cover() != nullptr) == pictures.empty())
    return "a file with pictures and without a cover, or the other way round";
  if(const tagcomp::Picture *small = file->cover(100); small && small->size > 100)
    return "a cover that is too large";
  if(file->isComplete() == source.gaveUp())
    return "a source that gave up unnoticed";
  return source.broken;
}

}  // namespace promises

#endif
