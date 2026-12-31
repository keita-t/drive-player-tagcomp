// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_ASF_H
#define TAGCOMP_TESTS_SUPPORT_ASF_H

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "support/bytes.h"

/// ASF files, object by object.
namespace build::asf {

/// The bytes of a GUID in its usual notation: the first three numbers are little-endian.
inline Data guid(const std::string &text)
{
  Data digits;
  for(const char c : text) {
    if(c != '-')
      digits += c;
  }
  Data out;
  for(std::size_t i = 0; i < digits.size(); i += 2)
    out += static_cast<char>(std::stoi(digits.substr(i, 2), nullptr, 16));
  std::reverse(out.begin(), out.begin() + 4);
  std::reverse(out.begin() + 4, out.begin() + 6);
  std::reverse(out.begin() + 6, out.begin() + 8);
  return out;
}

inline Data object(const std::string &type, const Data &data) { return guid(type) + le64(24 + data.size()) + data; }

/// A string as ASF has them, with a zero at the end.
inline Data string(std::string_view text) { return utf16le(text) + zeros(2); }

enum Type { Unicode = 0, Binary = 1, Boolean = 2, DWord = 3, QWord = 4, Word = 5 };

struct Attribute {
  std::string name;
  Type type = Unicode;
  Data value;
  unsigned stream = 0;
};

inline Attribute text(const std::string &name, std::string_view value, unsigned stream = 0) { return {name, Unicode, string(value), stream}; }
inline Attribute dword(const std::string &name, std::uint32_t value) { return {name, DWord, le32(value), 0}; }

inline Attribute picture(int type, const Data &image, const std::string &description = {}, const std::string &mimeType = "image/jpeg")
{
  return {"WM/Picture", Binary, byte(static_cast<unsigned>(type)) + le32(image.size()) + string(mimeType) + string(description) + image, 0};
}

inline Data file(const std::vector<Data> &objects, std::size_t mediaSize = 4096)
{
  Data inside;
  for(const Data &object : objects)
    inside += object;
  return object("75B22630-668E-11CF-A6D9-00AA0062CE6C", le32(objects.size()) + bytes({1, 2}) + inside) +
         object("75B22636-668E-11CF-A6D9-00AA0062CE6C", zeros(16) + le64(0) + bytes({1, 1}) + media(mediaSize));
}

struct FileProperties {
  std::uint64_t playMs = 0;
  std::uint64_t prerollMs = 0;
  bool broadcast = false;
  /// Units of 100 ns since 1601.
  std::uint64_t created = 0;
};

inline Data fileProperties(const FileProperties &properties)
{
  return object("8CABDCA1-A947-11CF-8EE4-00C00C205365",
                zeros(16) + le64(0) + le64(properties.created) + le64(0) + le64(properties.playMs * 10000) + le64(properties.playMs * 10000) +
                  le64(properties.prerollMs) + le32(properties.broadcast ? 1 : 2) + le32(0) + le32(0) + le32(0));
}

inline Data streamProperties() { return object("B7DC0791-A9B7-11CF-8EE6-00C00C205365", zeros(60)); }

inline Data contentDescription(const std::optional<std::string> &title, const std::optional<std::string> &author)
{
  const Data first = title ? string(*title) : Data();
  const Data second = author ? string(*author) : Data();
  return object("75B22633-668E-11CF-A6D9-00AA0062CE6C", le16(first.size()) + le16(second.size()) + zeros(6) + first + second);
}

inline Data extendedContentDescription(const std::vector<Attribute> &attributes)
{
  Data descriptors = le16(attributes.size());
  for(const Attribute &attribute : attributes) {
    const Data name = string(attribute.name);
    descriptors += le16(name.size()) + name + le16(attribute.type) + le16(attribute.value.size()) + attribute.value;
  }
  return object("D2D0A440-E307-11D2-97F0-00A0C95EA850", descriptors);
}

inline Data records(const std::string &type, const std::vector<Attribute> &attributes)
{
  Data data = le16(attributes.size());
  for(const Attribute &attribute : attributes) {
    const Data name = string(attribute.name);
    data += le16(0) + le16(attribute.stream) + le16(name.size()) + le16(attribute.type) + le32(attribute.value.size()) + name + attribute.value;
  }
  return object(type, data);
}

inline Data metadata(const std::vector<Attribute> &attributes) { return records("C5F8CBEA-5BAF-4877-8467-AA8C44FA4CCA", attributes); }
inline Data metadataLibrary(const std::vector<Attribute> &attributes) { return records("44231C94-9498-49D1-A141-1D134E457054", attributes); }
inline Data padding(std::size_t size) { return object("1806D474-CADF-4509-A4BA-9AABCB96AAE8", zeros(size)); }

inline Data headerExtension(const Data &objects)
{
  return object("5FBF03B5-A92E-11CF-8EE3-00C00C205365", zeros(16) + le16(6) + le32(objects.size()) + objects);
}

}  // namespace build::asf

#endif
