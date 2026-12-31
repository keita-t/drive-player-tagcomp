// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_PICTURE_H
#define TAGCOMP_SRC_PICTURE_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <tagcomp/picture.h>

#include "core/bytes.h"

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

/// The media type for what a file calls the type of an image: "image/jpeg" for "JPG" and "image/jpg".
std::string imageType(std::string_view stated);

/// The type of picture with the number \p stated, or PictureType::Other if ID3v2 defines none with it.
PictureType pictureType(std::uint32_t stated);

}  // namespace tagcomp

#endif
