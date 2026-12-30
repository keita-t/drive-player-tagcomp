// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_SRC_NAMES_H
#define TAGCOMP_SRC_NAMES_H

#include <cstddef>
#include <string>
#include <string_view>

namespace tagcomp {

/// What a native name means: the name the library gives it, and how it ranks among the native names with the
/// same meaning, the lowest number first.
struct KnownName {
  std::string name;
  int preference = 0;
};

/// The name for \p nativeName in a format where writers choose the names themselves, such as a Vorbis
/// comment. Such names say what they mean, so they are kept in upper case, except for the ones that are
/// other words for a common name: "ALBUM ARTIST" is ALBUMARTIST, "YEAR" is DATE.
KnownName freeFormName(std::string_view nativeName);

/// An entry of the table a format with fixed names has for them.
struct CodedName {
  std::string_view code;
  std::string_view name;
  int preference = 0;
};

/// The entry for \p code in \p table, or null.
template <std::size_t N>
const CodedName *findCode(const CodedName (&table)[N], std::string_view code)
{
  for(const CodedName &entry : table) {
    if(entry.code == code)
      return &entry;
  }
  return nullptr;
}

/// The name of genre \p number of ID3v1 and its extensions by Winamp, or an empty string if the list has
/// none. ID3v2 tags and iTunes item lists refer to genres by it.
std::string_view id3v1Genre(std::size_t number);

}  // namespace tagcomp

#endif
