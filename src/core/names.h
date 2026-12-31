// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_NAMES_H
#define TAGCOMP_SRC_NAMES_H

#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>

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

/// An entry of the table a format with fixed names has for them, which are text or numbers.
template <typename Code>
struct BasicCodedName {
  Code code;
  std::string_view name;
  int preference = 0;
};

using CodedName = BasicCodedName<std::string_view>;

/// The entry for \p code in \p table, or null.
template <typename Code, std::size_t N>
const BasicCodedName<Code> *findCode(const BasicCodedName<Code> (&table)[N], std::common_type_t<Code> code)
{
  for(const BasicCodedName<Code> &entry : table) {
    if(entry.code == code)
      return &entry;
  }
  return nullptr;
}

/// What \p code means according to \p table. The name is empty if it is not there.
template <typename Code, std::size_t N>
KnownName knownName(const BasicCodedName<Code> (&table)[N], std::common_type_t<Code> code)
{
  const BasicCodedName<Code> *entry = findCode(table, code);
  return entry ? KnownName {std::string(entry->name), entry->preference} : KnownName {};
}

/// The name of genre \p number of ID3v1 and its extensions by Winamp, or an empty string if the list has
/// none. ID3v2 tags and iTunes item lists refer to genres by it.
std::string_view id3v1Genre(std::size_t number);

}  // namespace tagcomp

#endif
