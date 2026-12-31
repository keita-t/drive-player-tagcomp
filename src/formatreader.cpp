// SPDX-License-Identifier: Apache-2.0
#include "formatreader.h"

#include <array>
#include <cmath>
#include <cstdio>

#include "text.h"

namespace tagcomp {

void TagBlock::add(const KnownName &known, std::string_view nativeName, std::string_view value, std::string_view language)
{
  // A tag takes far more memory than the few bytes of the file that can make one. Tagged files have less than a hundred.
  constexpr std::size_t MAX_TAGS = 10000;
  // One name in a file can be that of thousands of values, and every tag has a copy of it. Real names have a few dozen bytes.
  constexpr std::size_t MAX_NAMES_SIZE = 1024 * 1024;
  const std::size_t namesSize = known.name.size() + nativeName.size() + language.size();
  if(tags_.list.size() >= MAX_TAGS || namesSize > MAX_NAMES_SIZE - tags_.namesSize)
    return;
  Tag tag;
  tag.value = trimmed(value);
  if(tag.value.empty())
    return;
  tag.name = known.name;
  tag.form = form_;
  tag.nativeName = std::string(nativeName);
  tag.language = std::string(language);
  tag.precedence = precedence_ + known.preference;
  tags_.list.push_back(std::move(tag));
  tags_.namesSize += namesSize;
}

FormatReader::~FormatReader() = default;

std::optional<Picture> FormatReader::nextPicture()
{
  if(pictures_.empty())
    return std::nullopt;
  Picture next = std::move(pictures_.front());
  pictures_.pop_front();
  return next;
}

void FormatReader::setDuration(double milliseconds)
{
  // 2^53 is where a double stops telling whole numbers apart, and far beyond any real length.
  if(!(milliseconds > 0) || milliseconds > 9007199254740992.0)
    return;
  if(const auto rounded = std::llround(milliseconds); rounded > 0)
    duration_ = std::chrono::milliseconds(rounded);
}

std::string utcTime(std::int64_t seconds)
{
  if(seconds < 0 || seconds > 253402300799)
    return {};
  const std::int64_t days = seconds / 86400;
  const std::int64_t time = seconds % 86400;
  // The date of a day number in the proleptic Gregorian calendar, counted in 400-year eras from March 1st of
  // year 0 (H. Hinnant, "chrono-Compatible Low-Level Date Algorithms").
  const std::int64_t z = days + 719468;
  const std::int64_t era = z / 146097;
  const std::int64_t dayOfEra = z - era * 146097;
  const std::int64_t yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
  const std::int64_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const std::int64_t shiftedMonth = (5 * dayOfYear + 2) / 153;
  const int day = static_cast<int>(dayOfYear - (153 * shiftedMonth + 2) / 5 + 1);
  const int month = static_cast<int>(shiftedMonth < 10 ? shiftedMonth + 3 : shiftedMonth - 9);
  const int year = static_cast<int>(yearOfEra + era * 400 + (month <= 2 ? 1 : 0));

  std::array<char, 64> out {};
  const int length = std::snprintf(out.data(), out.size(), "%04d-%02d-%02dT%02d:%02d:%02dZ", year, month, day,
                                   static_cast<int>(time / 3600), static_cast<int>(time / 60 % 60), static_cast<int>(time % 60));
  return {out.data(), static_cast<std::size_t>(length)};
}

std::string imageType(std::string_view stated)
{
  std::string type = trimmed(stated);
  for(char &c : type) {
    if(c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  }
  if(type.empty() || type == "image/")
    return {};
  if(type.find('/') == std::string::npos)
    type.insert(0, "image/");
  return type == "image/jpg" ? "image/jpeg" : type;
}

PictureType pictureType(std::uint32_t stated)
{
  constexpr auto LAST = static_cast<std::uint32_t>(PictureType::PublisherLogo);
  return stated <= LAST ? static_cast<PictureType>(stated) : PictureType::Other;
}

}  // namespace tagcomp
