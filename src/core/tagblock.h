// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_TAGBLOCK_H
#define TAGCOMP_SRC_TAGBLOCK_H

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <tagcomp/tags.h>

#include "core/names.h"

namespace tagcomp {

/// The tags of a file, as far as they have been found.
struct FoundTags {
  std::vector<Tag> list;
  /// How many bytes the names and languages in the list have.
  std::size_t namesSize = 0;
};

/// Adds the values of one tag block of a file to its tags.
class TagBlock {
public:
  /// \p block counts the tag blocks of a file from the best on: all values of block 0 take precedence of those of
  /// block 1, whatever their preference within the block is.
  TagBlock(FoundTags &tags, TagForm form, int block = 0) : tags_(tags), form_(form), precedence_(block * 100) {}

  /// Adds \p value under \p known, unless it is blank or the file has more tags than a program can use.
  void add(const KnownName &known, std::string_view nativeName, std::string_view value, std::string_view language = {});

  void add(std::string_view name, std::string_view nativeName, std::string_view value)
  {
    add(KnownName {std::string(name)}, nativeName, value);
  }

private:
  FoundTags &tags_;
  const TagForm form_;
  const int precedence_;
};

}  // namespace tagcomp

#endif
