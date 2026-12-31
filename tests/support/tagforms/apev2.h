// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_APEV2_H
#define TAGCOMP_TESTS_SUPPORT_APEV2_H

#include <cstdint>
#include <string>

#include "support/bytes.h"

/// APE tags, item by item.
namespace build::apev2 {

enum Type { Text = 0, Binary = 1, Link = 2 };

inline Data item(const std::string &key, const Data &value, Type type = Text) { return le32(value.size()) + le32(static_cast<unsigned>(type) << 1) + key + '\0' + value; }

inline Data picture(const std::string &key, const std::string &fileName, const Data &image) { return item(key, fileName + '\0' + image, Binary); }

struct TagOptions {
  std::uint32_t version = 2000;
  std::uint32_t count = 1000;
  bool hasHeader = true;
};

/// The number of items that is stated is a limit, and the real one if it is lower does not matter here.
inline Data tag(const Data &items, const TagOptions &options = {})
{
  const auto end = [&](std::uint32_t flags) { return "APETAGEX" + le32(options.version) + le32(items.size() + 32) + le32(options.count) + le32(flags) + zeros(8); };
  return (options.hasHeader ? end(0xA0000000) : Data()) + items + end(options.hasHeader ? 0x80000000 : 0);
}

}  // namespace build::apev2

#endif
