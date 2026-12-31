// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_FORMATREADER_H
#define TAGCOMP_SRC_FORMATREADER_H

#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <tagcomp/picture.h>
#include <tagcomp/tags.h>

#include "core/picture.h"
#include "core/reader.h"
#include "core/tagblock.h"

namespace tagcomp {

/// Reads one format. A reader knows where its format keeps tags, how long a file plays and which pictures it has.
///
/// Nothing the bytes say makes a reader fail: a structure that is damaged, too large or not there is left
/// out. Every loop over a file's structures ends after a fixed number of them, so a file that consists of empty
/// structures costs a bounded number of reads as well.
class FormatReader {
public:
  explicit FormatReader(Reader &in) : in_(in) {}
  virtual ~FormatReader();

  FormatReader(const FormatReader &) = delete;
  FormatReader &operator=(const FormatReader &) = delete;

  /// Reads the tags and the duration, but no image. Returns false if the file is not of this format
  /// after all.
  virtual bool read() = 0;

  /// The next picture of the file, or nothing after the last one.
  virtual std::optional<Picture> nextPicture();

  /// The tags read() has found, which are handed over.
  std::vector<Tag> takeTags() { return std::move(tags_.list); }

  std::optional<std::chrono::milliseconds> duration() const { return duration_; }

protected:
  /// Sets the duration to \p milliseconds, unless that is not a length: not a number, zero or negative.
  void setDuration(double milliseconds);

  Reader &in_;
  FoundTags tags_;
  // The pictures read() has come across, for nextPicture().
  std::deque<Picture> pictures_;

private:
  std::optional<std::chrono::milliseconds> duration_;
};

/// "2020-05-06T07:08:09Z" for \p seconds since 1970-01-01, or an empty string if that is not between
/// 1970 and 9999.
std::string utcTime(std::int64_t seconds);

std::unique_ptr<FormatReader> makeAsfReader(Reader &in);
std::unique_ptr<FormatReader> makeCafReader(Reader &in);
std::unique_ptr<FormatReader> makeFlvReader(Reader &in);
std::unique_ptr<FormatReader> makeGymReader(Reader &in);
std::unique_ptr<FormatReader> makeMatroskaReader(Reader &in);
std::unique_ptr<FormatReader> makeMidiReader(Reader &in);
std::unique_ptr<FormatReader> makeMp4Reader(Reader &in);
std::unique_ptr<FormatReader> makeOggReader(Reader &in);
std::unique_ptr<FormatReader> makeOmaReader(Reader &in);
std::unique_ptr<FormatReader> makeRealMediaReader(Reader &in);
std::unique_ptr<FormatReader> makeRiffReader(Reader &in);
std::unique_ptr<FormatReader> makeTakReader(Reader &in);
std::unique_ptr<FormatReader> makeVgmReader(Reader &in);
std::unique_ptr<FormatReader> makeVqfReader(Reader &in);

}  // namespace tagcomp

#endif
