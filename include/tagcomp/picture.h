// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_PICTURE_H
#define TAGCOMP_PICTURE_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <tagcomp/export.h>

namespace tagcomp {

/// What a picture shows. The numbers are those of ID3v2, which other formats use too.
enum class PictureType {
  Other = 0,
  FileIcon = 1,
  OtherFileIcon = 2,
  FrontCover = 3,
  BackCover = 4,
  Leaflet = 5,
  Media = 6,
  LeadArtist = 7,
  Artist = 8,
  Conductor = 9,
  Band = 10,
  Composer = 11,
  Lyricist = 12,
  RecordingLocation = 13,
  DuringRecording = 14,
  DuringPerformance = 15,
  VideoCapture = 16,
  ColouredFish = 17,
  Illustration = 18,
  BandLogo = 19,
  PublisherLogo = 20,
};

/// A picture embedded in a file. MediaFile::readPicture() reads the image itself.
struct Picture {
  PictureType type = PictureType::Other;

  /// The media type the file states, such as "image/jpeg". It may be empty.
  std::string mimeType;

  std::string description;

  /// The name of the attached file, for formats that attach pictures as files (Matroska) or keep
  /// the name of the one they had (APE tags).
  std::string fileName;

  /// The size of the image in bytes.
  std::uint64_t size = 0;

private:
  friend class PictureAccess;

  // Where the image is in the file, unless it had to be decoded: then it is held here.
  std::uint64_t offset_ = 0;
  std::shared_ptr<const std::vector<std::uint8_t>> data_;
  // How well the picture suits as the cover, the lowest number first.
  int rank_ = 1;
};

}  // namespace tagcomp

#endif
