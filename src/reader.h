// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_SRC_READER_H
#define TAGCOMP_SRC_READER_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>

#include <tagcomp/mediafile.h>
#include <tagcomp/source.h>

#include "bytes.h"

namespace tagcomp {

/// Positioned reads over the file of a source, as the format readers make them: many, small and close
/// to each other.
///
/// A read is all or nothing. It gives exactly the bytes asked for, or nothing when some of them are past the
/// end of the file or cannot be had. A format reader takes "nothing" as "this structure is not there"
/// and never as a reason to read elsewhere.
///
/// The source is asked for at least Options::readSize bytes at once, and what it gave is kept, so
/// that the reads after it cost nothing. Once the source has refused a read it is not asked again: a
/// source that has failed stays failed, and the bytes at hand are still served.
class Reader {
public:
  Reader(Source &source, const Options &options);

  Reader(const Reader &) = delete;
  Reader &operator=(const Reader &) = delete;

  std::uint64_t size() const { return size_; }

  /// Options::maxTextSize.
  std::size_t maxTextSize() const { return maxTextSize_; }

  /// The \p length bytes at \p offset.
  std::optional<Bytes> read(std::uint64_t offset, std::size_t length) { return read(offset, length, true); }

  /// Like read(), for something large that nobody will ask for again. No second copy of it is kept.
  std::optional<Bytes> readOnce(std::uint64_t offset, std::size_t length) { return read(offset, length, false); }

  /// The \p length bytes at \p offset, unless they are more than Options::maxTextSize or than what is left of 16 times as much.
  std::optional<Bytes> readText(std::uint64_t offset, std::uint64_t length);

  /// Whether readText() may give \p length bytes, which count as given from then on. This is for text that is at hand already, in
  /// something that was read whole or had to be decoded.
  bool takeText(std::uint64_t length);

  /// Whether \p length bytes at \p offset lie inside the file.
  bool contains(std::uint64_t offset, std::uint64_t length) const;

  /// Whether the source gave everything it was asked for.
  bool isComplete() const { return !failed_; }

private:
  std::optional<Bytes> read(std::uint64_t offset, std::size_t length, bool keep);
  bool request(std::uint64_t offset, std::uint8_t *buffer, std::size_t length);

  Source &source_;
  const std::uint64_t size_;
  const std::size_t readSize_;
  const std::size_t maxTextSize_;
  // How much text may still be read.
  std::uint64_t remainingText_;
  bool failed_ = false;
  // What was read, by offset. The ranges do not overlap.
  std::map<std::uint64_t, Bytes> held_;
};

}  // namespace tagcomp

#endif
