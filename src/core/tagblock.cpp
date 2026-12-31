// SPDX-License-Identifier: Apache-2.0
#include "core/tagblock.h"

#include <utility>

#include "core/text.h"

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

}  // namespace tagcomp
