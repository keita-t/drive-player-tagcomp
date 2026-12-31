// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_WAVE64_H
#define TAGCOMP_TESTS_SUPPORT_WAVE64_H

#include <optional>
#include <string>

#include "support/bytes.h"
#include "support/formats/riff.h"

/// Wave64 files, chunk by chunk.
namespace build::wave64 {

/// The GUID that stands for a name of RIFF, but for "riff" and "list".
inline Data guid(const std::string &name) { return name + bytes({0xF3, 0xAC, 0xD3, 0x11, 0x8C, 0xD1, 0x00, 0xC0, 0x4F, 0x8E, 0xDB, 0x8A}); }

inline Data riffGuid() { return "riff" + bytes({0x2E, 0x91, 0xCF, 0x11, 0xA5, 0xD6, 0x28, 0xDB, 0x04, 0xC1, 0x00, 0x00}); }
inline Data listGuid() { return "list" + bytes({0x2F, 0x91, 0xCF, 0x11, 0xA5, 0xD6, 0x28, 0xDB, 0x04, 0xC1, 0x00, 0x00}); }
inline Data summaryGuid() { return bytes({0xBC, 0x94, 0x5F, 0x92, 0x5A, 0x52, 0xD2, 0x11, 0x86, 0xDC, 0x00, 0xC0, 0x4F, 0x8E, 0xDB, 0x8A}); }

/// The size counts the header, but not the zeros behind the data.
inline Data chunk(const Data &name, const Data &data, std::optional<std::uint64_t> statedSize = {})
{
  return name + le64(statedSize.value_or(24 + data.size())) + data + zeros((8 - data.size() % 8) % 8);
}

inline Data file(const Data &chunks) { return riffGuid() + le64(40 + chunks.size()) + guid("wave") + chunks; }

/// The format of a WAV file, without the header it has there.
inline Data fmt(const riff::Format &format = {}) { return chunk(guid("fmt "), riff::fmt(format).substr(8)); }
inline Data data(std::size_t size, std::optional<std::uint64_t> statedSize = {}) { return chunk(guid("data"), media(size), statedSize); }

inline Data summary(const Pairs &fields, std::optional<std::uint32_t> statedCount = {})
{
  Data entries;
  for(const auto &[name, value] : fields) {
    const Data text = utf16le(value) + zeros(2);
    entries += name + le32(text.size()) + text;
  }
  return chunk(summaryGuid(), le32(statedCount.value_or(static_cast<std::uint32_t>(fields.size()))) + entries);
}

}  // namespace build::wave64

#endif
