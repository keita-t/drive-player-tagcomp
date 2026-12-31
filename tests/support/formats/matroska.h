// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_MATROSKA_H
#define TAGCOMP_TESTS_SUPPORT_MATROSKA_H

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support/bytes.h"

/// Matroska files, element by element.
namespace build::matroska {

inline int widthOf(std::uint64_t value)
{
  int width = 1;
  while(width < 8 && value >> (8 * width) != 0)
    ++width;
  return width;
}

/// A size as a variable-length integer in as few bytes as can hold it.
inline Data size(std::uint64_t value)
{
  int width = 1;
  while(width < 8 && value >= (std::uint64_t {1} << (7 * width)) - 1)
    ++width;
  return big(value | std::uint64_t {1} << (7 * width), width);
}

inline Data element(std::uint32_t id, const Data &data) { return big(id, widthOf(id)) + size(data.size()) + data; }

/// An element whose size is not known, as live recordings have them.
inline Data unknownSizeElement(std::uint32_t id, const Data &data) { return big(id, widthOf(id)) + "\x01\xFF\xFF\xFF\xFF\xFF\xFF\xFF" + data; }

inline Data number(std::uint32_t id, std::uint64_t value) { return element(id, big(value, widthOf(value))); }
inline Data real(std::uint32_t id, double value) { return element(id, be64(bitsOf(value))); }

inline Data ebmlHeader(const std::string &docType = "matroska") { return element(0x1A45DFA3, element(0x4282, docType)); }

struct InfoOptions {
  std::optional<std::string> title;
  std::optional<double> duration;
  std::optional<std::uint64_t> timestampScale;
  Data more;
};

inline Data info(const InfoOptions &options)
{
  Data fields;
  if(options.timestampScale)
    fields += number(0x2AD7B1, *options.timestampScale);
  if(options.title)
    fields += element(0x7BA9, *options.title);
  if(options.duration)
    fields += real(0x4489, *options.duration);
  return element(0x1549A966, fields + options.more);
}

inline Data tracks() { return element(0x1654AE6B, Data(24, 'B')); }
inline Data cluster(std::size_t size) { return element(0x1F43B675, media(size)); }
inline Data padding(std::size_t size) { return element(0xEC, zeros(size)); }

struct Target {
  std::optional<unsigned> level;
  std::optional<std::uint64_t> track;
};

using Values = std::vector<std::pair<std::string, std::string>>;

inline Data tag(const Values &values, const Target &target = {})
{
  Data conditions;
  if(target.level)
    conditions += number(0x68CA, *target.level);
  if(target.track)
    conditions += number(0x63C5, *target.track);
  Data fields = element(0x63C0, conditions);
  for(const auto &[name, value] : values)
    fields += element(0x67C8, element(0x45A3, name) + element(0x4487, value));
  return element(0x7373, fields);
}

inline Data tags(const Data &tags) { return element(0x1254C367, tags); }

inline Data attachedFile(const std::string &name, const std::string &mediaType, const Data &data)
{
  return element(0x61A7, element(0x466E, name) + element(0x4660, mediaType) + element(0x465C, data) + number(0x46AE, 1));
}

inline Data attachments(const Data &files) { return element(0x1941A469, files); }

/// A child of the segment: an element, or a seek head that points to others by their labels.
struct Child {
  Child(Data data, std::string name = {}) : bytes(std::move(data)), label(std::move(name)) {}

  Data bytes;
  std::string label;
  std::vector<std::string> targets;
  std::map<std::string, std::uint32_t> claims;
};

/// A seek head with an entry for each of \p targets. An entry names the element that is there, or what \p claims says instead.
inline Child seekHead(std::vector<std::string> targets, std::string label = {}, std::map<std::string, std::uint32_t> claims = {})
{
  Child child {Data(), std::move(label)};
  child.targets = std::move(targets);
  child.claims = std::move(claims);
  return child;
}

inline std::uint32_t idOf(const Data &element)
{
  int width = 1;
  while(!(static_cast<unsigned char>(element[0]) & 0x100 >> width))
    ++width;
  std::uint32_t id = 0;
  for(int i = 0; i < width; ++i)
    id = id << 8 | static_cast<unsigned char>(element[static_cast<std::size_t>(i)]);
  return id;
}

struct FileOptions {
  bool unknownSegmentSize = false;
  std::string docType = "matroska";
};

inline Data file(const std::vector<Child> &children, const FileOptions &options = {})
{
  constexpr std::uint32_t SEEK_HEAD = 0x114D9B74;
  const auto indexOf = [&](const std::string &label) {
    for(std::size_t i = 0; i < children.size(); ++i) {
      if(children[i].label == label)
        return i;
    }
    throw std::invalid_argument("no child is labelled " + label);
  };
  std::vector<std::uint64_t> offsets(children.size());
  const auto bytesOf = [&](const Child &child) {
    if(child.targets.empty())
      return child.bytes;
    Data entries;
    for(const std::string &label : child.targets) {
      const std::size_t index = indexOf(label);
      const auto claim = child.claims.find(label);
      const std::uint32_t id = claim != child.claims.end() ? claim->second
                               : children[index].targets.empty() ? idOf(children[index].bytes) : SEEK_HEAD;
      // Positions always take 8 bytes, so that the size of a seek head does not depend on them.
      entries += element(0x4DBB, element(0x53AB, big(id, widthOf(id))) + element(0x53AC, be64(offsets[index])));
    }
    return element(SEEK_HEAD, entries);
  };
  std::uint64_t offset = 0;
  for(std::size_t i = 0; i < children.size(); ++i) {
    offsets[i] = offset;
    offset += bytesOf(children[i]).size();
  }
  Data body;
  for(const Child &child : children)
    body += bytesOf(child);
  constexpr std::uint32_t SEGMENT = 0x18538067;
  return ebmlHeader(options.docType) + (options.unknownSegmentSize ? unknownSizeElement(SEGMENT, body) : element(SEGMENT, body));
}

}  // namespace build::matroska

#endif
