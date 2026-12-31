// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_FORMATREADER_H
#define TAGCOMP_SRC_FORMATREADER_H

#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <tagcomp/mediafile.h>

#include "bytes.h"
#include "names.h"
#include "reader.h"

namespace tagcomp {

/// The part of a Picture its users do not see: where the image is, and how well it suits as the cover.
class PictureAccess {
public:
  static constexpr int FRONT_COVER = 0;

  /// \p picture with its image at \p offset of the file.
  static Picture at(Picture picture, std::uint64_t offset, std::uint64_t size)
  {
    picture.offset_ = offset;
    picture.size = size;
    return ranked(std::move(picture));
  }

  /// \p picture with the image \p data, which had to be decoded and is not in the file as it is. That is all a picture may hold: what the
  /// image was decoded with can be far larger, and a file can have many of them.
  static Picture holding(Picture picture, Bytes data)
  {
    picture.size = data.size();
    picture.data_ = std::make_shared<const Bytes>(std::move(data));
    return ranked(std::move(picture));
  }

  static void setRank(Picture &picture, int rank) { picture.rank_ = rank; }

  static int rank(const Picture &picture) { return picture.rank_; }
  static std::uint64_t offset(const Picture &picture) { return picture.offset_; }
  static const std::shared_ptr<const Bytes> &data(const Picture &picture) { return picture.data_; }

private:
  static Picture ranked(Picture picture)
  {
    picture.rank_ = picture.type == PictureType::FrontCover ? FRONT_COVER : FRONT_COVER + 1;
    return picture;
  }
};

/// The tags of a file, as far as they have been found.
struct FoundTags {
  std::vector<Tag> list;
  /// How many bytes the names and languages in the list have.
  std::size_t namesSize = 0;
};

/// Adds the values of one tag block of a file to its tags.
class TagBlock {
public:
  /// \p block counts the tag blocks of a file from the best on: all values of block 0 take precedence of those of
  /// block 1, whatever their preference within the block is.
  TagBlock(FoundTags &tags, TagForm form, int block = 0) : tags_(tags), form_(form), precedence_(block * 100) {}

  /// Adds \p value under \p known, unless it is blank or the file has more tags than a program can use.
  void add(const KnownName &known, std::string_view nativeName, std::string_view value, std::string_view language = {});

  void add(std::string_view name, std::string_view nativeName, std::string_view value)
  {
    add(KnownName {std::string(name)}, nativeName, value);
  }

private:
  FoundTags &tags_;
  const TagForm form_;
  const int precedence_;
};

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

/// The media type for what a file calls the type of an image: "image/jpeg" for "JPG" and "image/jpg".
std::string imageType(std::string_view stated);

/// The type of picture with the number \p stated, or PictureType::Other if ID3v2 defines none with it.
PictureType pictureType(std::uint32_t stated);

std::unique_ptr<FormatReader> makeAsfReader(Reader &in);
std::unique_ptr<FormatReader> makeCafReader(Reader &in);
std::unique_ptr<FormatReader> makeFlvReader(Reader &in);
std::unique_ptr<FormatReader> makeMatroskaReader(Reader &in);
std::unique_ptr<FormatReader> makeMidiReader(Reader &in);
std::unique_ptr<FormatReader> makeMp4Reader(Reader &in);
std::unique_ptr<FormatReader> makeOggReader(Reader &in);
std::unique_ptr<FormatReader> makeOmaReader(Reader &in);
std::unique_ptr<FormatReader> makeRealMediaReader(Reader &in);
std::unique_ptr<FormatReader> makeRiffReader(Reader &in);

}  // namespace tagcomp

#endif
