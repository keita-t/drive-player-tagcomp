// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_RIFF_H
#define TAGCOMP_TESTS_SUPPORT_RIFF_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "support/bytes.h"

/// WAV and AVI files, chunk by chunk.
namespace build::riff {

inline Data chunk(const std::string &id, const Data &data, std::optional<std::uint64_t> statedSize = {}, bool pad = true)
{
  return id + le32(statedSize.value_or(data.size())) + data + (pad && data.size() % 2 == 1 ? zeros(1) : Data());
}

inline Data list(const std::string &type, const Data &chunks) { return chunk("LIST", type + chunks); }

inline Data file(const std::string &form, const Data &chunks, const std::string &id = "RIFF", std::optional<std::uint64_t> statedSize = {})
{
  return id + le32(statedSize.value_or(form.size() + chunks.size())) + form + chunks;
}

inline Data wav(const Data &chunks) { return file("WAVE", chunks); }
inline Data avi(const Data &chunks) { return file("AVI ", chunks); }

inline Data info(const std::vector<std::pair<std::string, std::string>> &fields, bool pad = true)
{
  Data chunks;
  for(const auto &[id, value] : fields)
    chunks += chunk(id, value + '\0', {}, pad);
  return list("INFO", chunks);
}

struct Format {
  unsigned tag = 1;
  unsigned channels = 1;
  unsigned sampleRate = 16000;
  unsigned bits = 16;
  std::optional<unsigned> byteRate;
  /// The real format of an extensible one.
  std::optional<unsigned> subFormat;
};

inline Data fmt(const Format &format = {})
{
  Data data = le16(format.subFormat ? 0xFFFE : format.tag) + le16(format.channels) + le32(format.sampleRate) +
              le32(format.byteRate.value_or(format.sampleRate * format.channels * format.bits / 8)) +
              le16(format.channels * format.bits / 8) + le16(format.bits);
  if(format.subFormat)
    data += le16(22) + le16(format.bits) + le32(0) + le16(*format.subFormat) + zeros(14);
  return chunk("fmt ", data);
}

inline Data fact(std::uint32_t samples) { return chunk("fact", le32(samples)); }
inline Data data(std::size_t size, std::optional<std::uint64_t> statedSize = {}) { return chunk("data", media(size), statedSize); }
inline Data ds64(std::uint64_t dataSize, std::uint64_t samples = 0) { return chunk("ds64", le64(0) + le64(dataSize) + le64(samples) + le32(0)); }

inline Data avih(std::uint32_t microsecondsPerFrame, std::uint32_t frames)
{
  return chunk("avih", le32(microsecondsPerFrame) + zeros(12) + le32(frames) + zeros(36));
}

/// A stream of \p type that lasts \p length units of \p scale / \p rate seconds.
inline Data strl(const std::string &type, std::uint32_t scale, std::uint32_t rate, std::uint32_t length)
{
  return list("strl", chunk("strh", type + zeros(16) + le32(scale) + le32(rate) + le32(0) + le32(length) + zeros(20)) + chunk("strf", zeros(40)));
}

inline Data odml(std::uint32_t frames) { return list("odml", chunk("dmlh", le32(frames) + zeros(244))); }
inline Data hdrl(const Data &children) { return list("hdrl", children); }
inline Data movi(std::size_t size) { return list("movi", chunk("00dc", media(size))); }
inline Data idx1(std::size_t entries) { return chunk("idx1", zeros(16 * entries)); }

}  // namespace build::riff

#endif
