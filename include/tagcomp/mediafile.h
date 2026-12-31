// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_MEDIAFILE_H
#define TAGCOMP_MEDIAFILE_H

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <tagcomp/export.h>
#include <tagcomp/picture.h>
#include <tagcomp/source.h>
#include <tagcomp/tags.h>

namespace tagcomp {

/// The containers the library reads.
enum class Format {
  Matroska,   ///< Matroska and WebM (.mkv, .mka, .webm)
  Wave,       ///< WAV, RF64 and BW64 (.wav)
  Avi,        ///< AVI (.avi)
  Asf,        ///< Windows Media (.wma, .wmv, .asf)
  Ogg,        ///< Ogg with Theora, Ogg Media, Vorbis, Opus, FLAC or Speex streams (.ogv, .ogm, .ogg)
  Mp4,        ///< MP4, QuickTime and 3GPP (.mp4, .m4a, .m4b, .m4v, .mov, .3gp, .3g2, .3ga)
  Caf,        ///< Core Audio Format (.caf)
  Flv,        ///< Flash Video (.flv)
  RealMedia,  ///< RealMedia (.rm, .rmvb, .ra)
  Oma,        ///< OpenMG audio (.oma, .aa3)
  Midi,       ///< Standard MIDI Files (.mid, .midi, .kar)
  Wave64,     ///< Sony Wave64 (.w64)
  RiffMidi,   ///< Standard MIDI Files in RIFF (.rmi)
  Tak,        ///< TAK (.tak)
  TwinVq,     ///< TwinVQ, also known as SoundVQ (.vqf)
  Gym,        ///< GYM with a header (.gym)
  Vgm,        ///< VGM, by itself or compressed with gzip (.vgm, .vgz)
};

/// A name for \p format that can be shown to a user, such as "Matroska".
TAGCOMP_EXPORT std::string_view nameOf(Format format);

/// The format \p source has according to its first bytes, or nothing if the library does not read it.
/// This only looks at the beginning: a damaged file can still fail to open. That takes 16 bytes. Of a
/// compressed file it takes about 1 KiB, and never more than 4 KiB: one that does not show by then what is
/// inside has no format here, even if it can be opened.
TAGCOMP_EXPORT std::optional<Format> detectFormat(Source &source);

/// How a file is read. The defaults suit local files as well as files behind a network.
struct Options {
  /// The least number of bytes to ask a source for at once. The structures that hold tags are small and
  /// often lie next to each other, so one larger read serves many of them.
  std::size_t readSize = 64 * 1024;

  /// The most bytes that a structure with tags may have. A larger one is left out, and so is every further
  /// one once a file has given 16 times as much. Otherwise a damaged or hostile file could make the library
  /// read all of it into memory. Pictures do not count, because they are read by themselves.
  ///
  /// The tags of an Ogg file do not say how large they are, and have the pictures inside. This much of the
  /// beginning of the file is read for them, and what does not fit is left out. The default has room for a
  /// picture of about 780 kB, and 4 MiB for one of 3.1 MB. The reading ends with the tags, so a larger value
  /// only costs something for files with large pictures.
  std::size_t maxTagSize = 1024 * 1024;
};

/// A media file whose tags have been read.
///
/// \code
/// if (auto file = tagcomp::MediaFile::open("concert.mkv")) {
///   std::cout << file->tags().text("TITLE") << '\n';
///   if (const tagcomp::Picture *cover = file->cover())
///     show(file->readPicture(*cover));
/// }
/// \endcode
///
/// Opening reads the structures that hold text and the length, and skips the media between them.
/// Pictures are looked for when they are first asked for and read one by one, so a file costs no more
/// than what is used of it. Files are only read, never changed.
///
/// Different objects can be used from different threads at the same time, one object cannot.
class TAGCOMP_EXPORT MediaFile {
public:
  /// Opens the file of \p source, which must outlive the returned object. Returns nothing if the
  /// library does not read files of this format.
  static std::optional<MediaFile> open(Source &source, const Options &options = {});

  /// Opens the file of \p source, which the returned object keeps as long as it needs it.
  static std::optional<MediaFile> open(std::unique_ptr<Source> source, const Options &options = {});

  /// Opens a file of the local file system.
  static std::optional<MediaFile> open(const std::filesystem::path &path, const Options &options = {});

  ~MediaFile();
  MediaFile(MediaFile &&) noexcept;
  MediaFile &operator=(MediaFile &&) noexcept;

  Format format() const;

  const Tags &tags() const;

  /// How long the file plays, or nothing if it does not say or cannot tell. It can be wrong if isComplete()
  /// is false.
  std::optional<std::chrono::milliseconds> duration() const;

  /// All pictures of the file, in the order the file has them.
  const std::vector<Picture> &pictures();

  /// The picture that represents the file best, of those not larger than \p maxSize bytes: its front
  /// cover, or its first picture if none is marked as such. Null if there is none. The pointer stays
  /// valid until pictures() or cover() is called again.
  ///
  /// This can cost less than pictures(), because the search ends at the front cover.
  const Picture *cover(std::uint64_t maxSize = std::numeric_limits<std::uint64_t>::max());

  /// Reads the image of \p picture, one of this file's. Returns an empty vector if it cannot be read.
  /// The image is not kept, so calling this again can ask the source again.
  std::vector<std::uint8_t> readPicture(const Picture &picture);

  /// Whether every read succeeded so far. If not, the source failed or gave up, and something the file
  /// has may be missing. The tags and pictures that are there are right.
  ///
  /// The length may not be, because what corrects it can be among the missing: that an MP4 file is
  /// fragmented, which leaves the length of its first part, or the exact number of samples behind the
  /// audio of a WAV or CAF file, which leaves an estimate.
  bool isComplete() const;

private:
  class Implementation;
  explicit MediaFile(std::unique_ptr<Implementation> implementation);

  std::unique_ptr<Implementation> implementation_;
};

}  // namespace tagcomp

#endif
