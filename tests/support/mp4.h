// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_TESTS_SUPPORT_MP4_H
#define TAGCOMP_TESTS_SUPPORT_MP4_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "bytes.h"

/// Files of the MP4 family, box by box. The copyright sign in a type is the byte A9.
namespace build::mp4 {

inline Data box(const Data &type, const Data &data = {}) { return be32(8 + data.size()) + type + data; }

/// A box whose size takes 64 bits, as one larger than 4 GiB has it.
inline Data longBox(const Data &type, const Data &data) { return be32(1) + type + be64(16 + data.size()) + data; }

inline Data fullBox(const Data &type, const Data &data, unsigned version = 0) { return box(type, bytes({version, 0, 0, 0}) + data); }

inline Data ftyp(const std::string &brand = "isom") { return box("ftyp", brand + be32(512) + brand); }
inline Data mdat(std::size_t size) { return box("mdat", media(size)); }
inline Data trak(std::size_t size) { return box("trak", media(size)); }
/// A track that has nothing but its header.
inline Data track(std::uint32_t id, unsigned version = 0) { return box("trak", fullBox("tkhd", zeros(version == 1 ? 16 : 8) + be32(id) + zeros(68), version)); }
inline Data moov(const Data &children) { return box("moov", children); }
inline Data udta(const Data &children) { return box("udta", children); }

struct MovieHeader {
  std::uint32_t timeScale = 600;
  std::uint64_t duration = 0;
  /// Seconds since 1904.
  std::uint64_t created = 0;
  unsigned version = 0;
};

inline Data mvhd(const MovieHeader &header)
{
  const int width = header.version == 1 ? 8 : 4;
  return fullBox("mvhd", big(header.created, width) + big(0, width) + be32(header.timeScale) + big(header.duration, width) + zeros(80), header.version);
}

struct Reference {
  std::size_t size = 0;
  std::uint32_t duration = 0;
  /// Whether it is to another index and not to media.
  bool isIndex = false;
};

/// A segment index with times in milliseconds, whose first reference is to what is \p offset bytes behind it.
inline Data sidx(std::uint32_t track, std::uint32_t start, std::size_t offset, const std::vector<Reference> &references)
{
  Data out;
  for(const Reference &reference : references)
    out += be32((reference.isIndex ? 0x80000000U : 0U) | reference.size) + be32(reference.duration) + be32(0);
  return fullBox("sidx", be32(track) + be32(1000) + be32(start) + be32(offset) + be16(0) + be16(references.size()) + out);
}

inline Data handler(const std::string &type) { return fullBox("hdlr", zeros(4) + type + zeros(13)); }

// The iTunes item list.

inline Data data(std::uint32_t type, const Data &value) { return box("data", be32(type) + be32(0) + value); }
inline Data itunes(const Data &items) { return fullBox("meta", handler("mdir") + box("ilst", items)); }
inline Data item(const Data &type, const std::string &text) { return box(type, data(1, text)); }
inline Data position(const Data &type, unsigned number, unsigned total) { return box(type, data(0, zeros(2) + be16(number) + be16(total) + zeros(2))); }
inline Data cover(const Data &image) { return box("covr", data(13, image)); }

inline Data freeForm(const std::string &domain, const std::string &name, const std::string &value)
{
  return box("----", fullBox("mean", domain) + fullBox("name", name) + data(1, value));
}

// QuickTime metadata.

inline Data quickTime(const std::vector<std::pair<std::string, std::string>> &entries)
{
  Data names;
  Data items;
  std::uint32_t number = 0;
  for(const auto &[name, value] : entries) {
    names += be32(8 + name.size()) + "mdta" + name;
    items += box(be32(++number), data(1, value));
  }
  return box("meta", handler("mdta") + fullBox("keys", be32(entries.size()) + names) + box("ilst", items));
}

// QuickTime user data. The codes are ISO 639-2/T codes and those of the classic Mac.

constexpr unsigned UND = 0x55C4;
constexpr unsigned JPN = 0x2A0E;
constexpr unsigned MAC_ENGLISH = 0;
constexpr unsigned MAC_JAPANESE = 11;
constexpr unsigned MAC_UNSPECIFIED = 0x7FFF;

/// \p text after its size and its language. The size can also count these two, as QuickTime's specification has it.
inline Data userText(const Data &type, const Data &text, unsigned language = UND, bool sizeCountsAll = false)
{
  return box(type, be16(text.size() + (sizeCountsAll ? 4U : 0U)) + be16(language) + text);
}

// 3GPP asset information.

inline Data asset(const Data &type, const Data &text, unsigned language = UND) { return fullBox(type, be16(language) + text); }

}  // namespace build::mp4

#endif
