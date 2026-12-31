// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_TESTFILE_H
#define TAGCOMP_TESTS_SUPPORT_TESTFILE_H

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include <tagcomp/tagcomp.h>

#include "support/bytes.h"

/// What most programs want to know of a file, to compare all of it at once: a test that only looks at the title would not notice an
/// artist that is not in the file.
class Summary {
public:
  Summary &title(std::string value) { title_ = std::move(value); return *this; }
  Summary &artist(std::string value) { artist_ = std::move(value); return *this; }
  Summary &album(std::string value) { album_ = std::move(value); return *this; }
  Summary &albumArtist(std::string value) { albumArtist_ = std::move(value); return *this; }
  Summary &genre(std::string value) { genre_ = std::move(value); return *this; }
  Summary &year(int value) { year_ = value; return *this; }
  Summary &track(int value) { track_ = value; return *this; }
  Summary &disc(int value) { disc_ = value; return *this; }
  /// In milliseconds.
  Summary &duration(long long value) { duration_ = value; return *this; }

  static Summary of(const tagcomp::MediaFile &file)
  {
    const tagcomp::Tags &tags = file.tags();
    Summary summary;
    summary.title(tags.text("TITLE")).artist(tags.text("ARTIST")).album(tags.text("ALBUM")).albumArtist(tags.text("ALBUMARTIST"));
    summary.genre(tags.text("GENRE")).year(tags.year().value_or(0)).track(tags.number("TRACKNUMBER").value_or(0));
    summary.disc(tags.number("DISCNUMBER").value_or(0)).duration(file.duration() ? file.duration()->count() : 0);
    return summary;
  }

  friend bool operator==(const Summary &a, const Summary &b)
  {
    return a.title_ == b.title_ && a.artist_ == b.artist_ && a.album_ == b.album_ && a.albumArtist_ == b.albumArtist_ && a.genre_ == b.genre_ &&
           a.year_ == b.year_ && a.track_ == b.track_ && a.disc_ == b.disc_ && a.duration_ == b.duration_;
  }

  friend std::ostream &operator<<(std::ostream &out, const Summary &summary)
  {
    return out << "{title: " << summary.title_ << ", artist: " << summary.artist_ << ", album: " << summary.album_
               << ", albumArtist: " << summary.albumArtist_ << ", genre: " << summary.genre_ << ", year: " << summary.year_
               << ", track: " << summary.track_ << ", disc: " << summary.disc_ << ", duration: " << summary.duration_ << "}";
  }

private:
  std::string title_, artist_, album_, albumArtist_, genre_;
  int year_ = 0, track_ = 0, disc_ = 0;
  long long duration_ = 0;
};

/// Bytes in memory that know what was read of them, and can refuse to give more.
class RecordingSource final : public tagcomp::Source {
public:
  explicit RecordingSource(const build::Data &data) : data_(data) {}

  std::uint64_t size() override { return data_.size(); }

  bool read(std::uint64_t offset, void *buffer, std::size_t length) override
  {
    if(reads.size() >= maxReads || offset > data_.size() || length > data_.size() - offset) {
      ++refused;
      return false;
    }
    reads.emplace_back(offset, length);
    std::memcpy(buffer, data_.data() + offset, length);
    return true;
  }

  /// Whether the byte at \p offset was read.
  bool hasRead(std::uint64_t offset) const
  {
    return std::any_of(reads.begin(), reads.end(), [offset](const auto &read) { return offset >= read.first && offset - read.first < read.second; });
  }

  std::uint64_t bytesRead() const
  {
    std::uint64_t sum = 0;
    for(const auto &read : reads)
      sum += read.second;
    return sum;
  }

  std::vector<std::pair<std::uint64_t, std::size_t>> reads;
  std::size_t maxReads = std::numeric_limits<std::size_t>::max();
  std::size_t refused = 0;

private:
  const build::Data &data_;
};

/// Writes \p data into the folder that the environment variable TAGCOMP_KEEP_FILES names, if there is one. The fuzzer starts from the
/// files of the tests, which show it every structure the library knows.
inline void keep(const build::Data &data)
{
  constexpr std::size_t LARGEST = 20000;
  const char *folder = std::getenv("TAGCOMP_KEEP_FILES");
  if(!folder || data.size() > LARGEST)
    return;
  std::ofstream out(std::filesystem::path(folder) / std::to_string(std::hash<build::Data>()(data)), std::ios::binary);
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

/// A file that is opened from bytes in memory.
class TestFile {
public:
  explicit TestFile(build::Data bytes, const tagcomp::Options &options = {}, std::size_t maxReads = std::numeric_limits<std::size_t>::max()) :
    data(std::move(bytes)), source(data)
  {
    keep(data);
    source.maxReads = maxReads;
    media = tagcomp::MediaFile::open(source, options);
  }

  TestFile(const TestFile &) = delete;
  TestFile &operator=(const TestFile &) = delete;

  /// Whether the library reads the file at all.
  explicit operator bool() const { return media.has_value(); }

  Summary summary() const { return media ? Summary::of(*media) : Summary().title("the file was not read"); }

  std::string text(std::string_view name) const { return media->tags().text(name); }

  /// The image of the cover, or an empty string.
  build::Data cover()
  {
    const tagcomp::Picture *picture = media ? media->cover() : nullptr;
    return picture ? image(*picture) : build::Data();
  }

  build::Data image(const tagcomp::Picture &picture)
  {
    const std::vector<std::uint8_t> bytes = media->readPicture(picture);
    return {bytes.begin(), bytes.end()};
  }

  const build::Data data;
  RecordingSource source;
  std::optional<tagcomp::MediaFile> media;
};

/// Options that read as little as possible at once, so that every read of a walk can be counted.
inline tagcomp::Options exactReads()
{
  tagcomp::Options options;
  options.readSize = 1;
  return options;
}

#endif
