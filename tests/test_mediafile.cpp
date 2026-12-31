// SPDX-License-Identifier: Apache-2.0
//
// What the interface promises, whatever the format of a file is.
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "support/formats/matroska.h"
#include "support/formats/riff.h"
#include "support/samples.h"
#include "support/testfile.h"

using namespace build;

namespace {

struct Sample {
  std::string name;
  tagcomp::Format format;
  Summary summary;
  bool hasCover = false;
};

Summary fields() { return Summary().title("Sample title").artist("Sample artist").album("Sample album").genre("Sample genre").year(2019).track(3); }
Summary allFields() { return fields().albumArtist("Sample album artist").disc(1); }

/// What tests/data/generate.sh has written, as far as FFmpeg can write it into the format. The TwinVQ file has the tags of a real one.
const std::vector<Sample> &expectations()
{
  using tagcomp::Format;
  static const std::vector<Sample> all {
    {"sample.mka", Format::Matroska, allFields().duration(1008), true},
    {"sample.webm", Format::Matroska, allFields().duration(1000)},
    {"sample.wav", Format::Wave, fields().duration(1000)},
    {"sample.avi", Format::Avi, fields().duration(1200)},
    {"sample.wma", Format::Asf, allFields().duration(1024)},
    {"sample.ogv", Format::Ogg, allFields().duration(1000)},
    {"sample.m4a", Format::Mp4, allFields().duration(1000), true},
    {"sample.mp4", Format::Mp4, allFields().duration(1000)},
    {"sample.mov", Format::Mp4, Summary().title("Sample title").artist("Sample artist").album("Sample album").genre("Sample genre").year(2019).duration(1000)},
    {"sample-keys.mov", Format::Mp4, allFields().duration(1000)},
    {"sample.3gp", Format::Mp4, fields().duration(1000)},
    {"sample-fragmented.m4a", Format::Mp4, allFields()},
    {"sample.caf", Format::Caf, allFields().duration(1000)},
    {"sample.flv", Format::Flv, allFields().duration(1000)},
    {"sample.rm", Format::RealMedia, Summary().title("Sample title").duration(1000)},
    {"sample.w64", Format::Wave64, Summary().duration(1000)},
    {"sample.rmi", Format::RiffMidi, Summary().title("Sample title").artist("Sample artist").album("Sample album").genre("Sample genre").year(2019).duration(1000)},
    {"sample.gym", Format::Gym, Summary().title("Sample title").album("Sample album").duration(1000)},
    {"sample.vgm", Format::Vgm, Summary().title("Sample title").artist("Sample artist").album("Sample album").year(2019).duration(1000)},
    {"sample.vgz", Format::Vgm, Summary().title("Sample title").artist("Sample artist").album("Sample album").year(2019).duration(1000)},
    {"sample.tak", Format::Tak, allFields().duration(126746)},
    {"sample.vqf", Format::TwinVq, Summary().title("Achterbahn").artist("Bl\u00FCmchen").duration(1000)},
  };
  return all;
}

/// A source that fails like a lost connection.
class FailingSource final : public tagcomp::Source {
public:
  std::uint64_t size() override { return 1000; }
  bool read(std::uint64_t, void *, std::size_t) override { throw std::runtime_error("the connection is gone"); }
};

}  // namespace

TEST(Samples, HaveTheTagsTheyWereWrittenWith)
{
  const Data cover = samples::read("cover.jpg");
  for(const Sample &expected : expectations()) {
    SCOPED_TRACE(expected.name);
    auto file = tagcomp::MediaFile::open(samples::path(expected.name));
    ASSERT_TRUE(file);
    EXPECT_EQ(file->format(), expected.format);
    EXPECT_EQ(Summary::of(*file), expected.summary);
    EXPECT_TRUE(file->isComplete());
    const tagcomp::Picture *picture = file->cover();
    ASSERT_EQ(picture != nullptr, expected.hasCover);
    if(picture) {
      const std::vector<std::uint8_t> image = file->readPicture(*picture);
      EXPECT_EQ(Data(image.begin(), image.end()), cover);
      EXPECT_EQ(picture->mimeType, "image/jpeg");
    }
  }
}

TEST(Samples, AreReadTheSameInPiecesOfAnySize)
{
  for(const Sample &expected : expectations()) {
    SCOPED_TRACE(expected.name);
    const Data data = samples::read(expected.name);
    for(const std::size_t readSize : {std::size_t {0}, std::size_t {1}, std::size_t {7}, std::size_t {100}, std::size_t {4096}, std::size_t {1} << 24}) {
      tagcomp::Options options;
      options.readSize = readSize;
      TestFile file(data, options);
      EXPECT_EQ(file.summary(), expected.summary) << readSize;
      EXPECT_EQ(file.cover().empty(), !expected.hasCover) << readSize;
    }
  }
}

TEST(Samples, NoByteIsReadTwice)
{
  for(const Sample &expected : expectations()) {
    SCOPED_TRACE(expected.name);
    tagcomp::Options options;
    options.readSize = 50;
    TestFile file(samples::read(expected.name), options);
    file.media->pictures();
    std::vector<bool> seen(file.data.size());
    for(const auto &[offset, length] : file.source.reads) {
      for(std::size_t i = 0; i < length; ++i) {
        ASSERT_FALSE(seen[static_cast<std::size_t>(offset) + i]) << offset + i;
        seen[static_cast<std::size_t>(offset) + i] = true;
      }
    }
  }
}

TEST(Samples, HaveNoWrongValuesWhenTheyAreCutOff)
{
  for(const Sample &expected : expectations()) {
    SCOPED_TRACE(expected.name);
    const Data data = samples::read(expected.name);
    const TestFile whole(data);
    // The last value can be cut off as well.
    const auto isRight = [&whole](const tagcomp::Tag &tag) {
      const tagcomp::Tags &tags = whole.media->tags();
      return std::any_of(tags.begin(), tags.end(), [&tag](const auto &right) { return right.name == tag.name && right.value.rfind(tag.value, 0) == 0; });
    };
    for(std::size_t size = 0; size < data.size(); size += 1 + data.size() / 400) {
      TestFile file(data.substr(0, size));
      if(!file)
        continue;
      file.cover();
      for(const tagcomp::Tag &tag : file.media->tags())
        EXPECT_TRUE(isRight(tag)) << size << ": " << tag.name << '=' << tag.value;
    }
  }
}

TEST(Samples, HaveNoWrongValuesWhenTheSourceGivesUp)
{
  for(const Sample &expected : expectations()) {
    SCOPED_TRACE(expected.name);
    const Data data = samples::read(expected.name);
    std::set<std::string> values;
    tagcomp::Options options;
    options.readSize = 200;
    const TestFile whole(data, options);
    for(const tagcomp::Tag &tag : whole.media->tags())
      values.insert(tag.name + '=' + tag.value);
    for(std::size_t reads = 0; reads < whole.source.reads.size(); ++reads) {
      TestFile file(data, options, reads);
      EXPECT_LE(file.source.refused, 1U) << "a source that has given up is not asked again";
      if(!file)
        continue;
      EXPECT_FALSE(file.media->isComplete()) << reads;
      const auto duration = file.media->duration();
      EXPECT_TRUE(!duration || duration == whole.media->duration()) << reads;
      for(const tagcomp::Tag &tag : file.media->tags())
        EXPECT_TRUE(values.count(tag.name + '=' + tag.value)) << reads << ": " << tag.name << '=' << tag.value;
    }
  }
}

TEST(MediaFile, OtherBytesAreNotRead)
{
  EXPECT_FALSE(TestFile(""));
  EXPECT_FALSE(TestFile("x"));
  EXPECT_FALSE(TestFile(Data(100000, 'x')));
  EXPECT_FALSE(TestFile(media(100000)));
  EXPECT_FALSE(tagcomp::MediaFile::open(samples::path("cover.jpg")));
  EXPECT_FALSE(tagcomp::MediaFile::open(samples::path("no such file")));
  EXPECT_FALSE(tagcomp::MediaFile::open(samples::path(""))) << "a folder is no file";
}

TEST(MediaFile, TheFormatIsKnownFromTheStart)
{
  for(const Sample &expected : expectations()) {
    const Data data = samples::read(expected.name);
    RecordingSource source(data);
    EXPECT_EQ(tagcomp::detectFormat(source), expected.format) << expected.name;
    // What a compressed file is only shows when its start is decompressed.
    EXPECT_LE(source.bytesRead(), expected.name == "sample.vgz" ? data.size() : 16U) << expected.name;
  }
  const Data other = "This is a text.";
  RecordingSource source(other);
  EXPECT_EQ(tagcomp::detectFormat(source), std::nullopt);
}

TEST(MediaFile, AnExceptionOfASourceReachesTheCaller)
{
  FailingSource source;
  EXPECT_THROW(tagcomp::MediaFile::open(source), std::runtime_error);
}

TEST(MediaFile, CanKeepItsSource)
{
  const Data data = samples::read("sample.mka");
  auto file = tagcomp::MediaFile::open(std::make_unique<tagcomp::MemorySource>(data.data(), data.size()));
  ASSERT_TRUE(file);
  const tagcomp::MediaFile moved = std::move(*file);
  EXPECT_EQ(moved.tags().text("TITLE"), "Sample title");
  file = tagcomp::MediaFile::open(std::make_unique<tagcomp::MemorySource>(data.data(), 0));
  EXPECT_FALSE(file);
}

TEST(MediaFile, CanBeMoved)
{
  TestFile file(build::riff::wav(build::riff::fmt() + build::riff::info({{"INAM", "Title"}}) + build::riff::data(320)));
  tagcomp::MediaFile moved = std::move(*file.media);
  EXPECT_EQ(moved.tags().text("TITLE"), "Title");
  file.media = std::move(moved);
  EXPECT_EQ(file.text("TITLE"), "Title");
}

TEST(MediaFile, PicturesCanBeAskedForInAnyOrder)
{
  const Data data = matroska::file({matroska::attachments(matroska::attachedFile("a.jpg", "image/jpeg", "a") + matroska::attachedFile("cover.jpg", "image/jpeg", "cover") +
                                                          matroska::attachedFile("b.png", "image/png", "b"))});
  TestFile file(data);
  EXPECT_EQ(file.cover(), "cover");
  const auto pictures = file.media->pictures();
  ASSERT_EQ(pictures.size(), 3U);
  EXPECT_EQ(file.image(pictures[2]), "b");
  EXPECT_EQ(file.image(pictures[0]), "a");
  EXPECT_EQ(file.cover(), "cover");
  EXPECT_EQ(file.media->pictures().size(), 3U);
}

TEST(MediaFile, FormatsAndTagFormsHaveNames)
{
  EXPECT_EQ(tagcomp::nameOf(tagcomp::Format::RealMedia), "RealMedia");
  EXPECT_EQ(tagcomp::nameOf(tagcomp::TagForm::ItunesItems), "iTunes item list");
  std::set<std::string_view> names;
  for(int i = 0; i <= static_cast<int>(tagcomp::Format::Vgm); ++i)
    EXPECT_TRUE(names.insert(tagcomp::nameOf(static_cast<tagcomp::Format>(i))).second) << i;
  for(int i = 0; i <= static_cast<int>(tagcomp::TagForm::Gd3); ++i)
    EXPECT_TRUE(names.insert(tagcomp::nameOf(static_cast<tagcomp::TagForm>(i))).second) << i;
  EXPECT_EQ(names.count(""), 0U);
  EXPECT_EQ(tagcomp::nameOf(static_cast<tagcomp::Format>(1000)), "") << "a program can have been built for a later version";
  EXPECT_EQ(tagcomp::nameOf(static_cast<tagcomp::TagForm>(1000)), "");
}

TEST(Tags, AreOrderedByPrecedence)
{
  std::vector<tagcomp::Tag> list;
  const auto add = [&list](std::string name, std::string value, int precedence) {
    tagcomp::Tag tag;
    tag.name = std::move(name);
    tag.value = std::move(value);
    tag.precedence = precedence;
    list.push_back(std::move(tag));
  };
  add("ARTIST", "Another spelling", 100);
  add("ARTIST", "One", 0);
  add("ARTIST", "Two", 0);
  add("TRACKNUMBER", "A3", 0);
  add("TRACKNUMBER", "3/12", 100);
  add("DATE", "last summer", 0);
  add("RELEASEDATE", "on 2004-08-01", 1);
  add("", "nameless", 0);
  add("BPM", "99999999999", 0);
  const tagcomp::Tags tags(list);
  EXPECT_EQ(tags.text("artist"), "One");
  EXPECT_EQ(tags.values("Artist"), (std::vector<std::string> {"One", "Two"}));
  EXPECT_EQ(tags.text("TRACKNUMBER"), "A3");
  EXPECT_EQ(tags.number("TRACKNUMBER"), 3) << "the first value that starts with a number";
  EXPECT_EQ(tags.year(), 2004);
  EXPECT_EQ(tags.find("ALBUM"), nullptr);
  EXPECT_EQ(tags.text("ALBUM"), "");
  EXPECT_TRUE(tags.values("ALBUM").empty());
  EXPECT_EQ(tags.find(""), nullptr);
  EXPECT_EQ(tags.number("ARTIST"), std::nullopt);
  EXPECT_EQ(tags.number("BPM"), std::nullopt) << "too large for a number";
  EXPECT_EQ(tags.size(), 9U);
  EXPECT_EQ(tags[0].value, "One");
  EXPECT_EQ(tags[7].value, "Another spelling") << "those of the same precedence stay in their order";
  EXPECT_EQ(tags[8].value, "3/12");
  EXPECT_TRUE(tagcomp::Tags().empty());
}

TEST(FileSource, ReadsAFileAnywhere)
{
  const Data data = samples::read("sample.wav");
  tagcomp::FileSource source(samples::path("sample.wav"));
  ASSERT_TRUE(source.isOpen());
  EXPECT_EQ(source.size(), data.size());
  std::vector<char> buffer(100);
  EXPECT_TRUE(source.read(1000, buffer.data(), buffer.size()));
  EXPECT_EQ(Data(buffer.begin(), buffer.end()), data.substr(1000, 100));
  EXPECT_FALSE(source.read(data.size() - 10, buffer.data(), buffer.size()));
}

TEST(FileSource, IsNotOpenWithoutAFile)
{
  tagcomp::FileSource source(samples::path("no such file"));
  EXPECT_FALSE(source.isOpen());
  EXPECT_EQ(source.size(), 0U);
  char byte;
  EXPECT_FALSE(source.read(0, &byte, 1));
}

TEST(FileSource, OpensPathsInAnyScript)
{
  const std::filesystem::path path = std::filesystem::temp_directory_path() / samples::fromUtf8("tagcomp \u6771\u4EAC \u00E9.wav");
  std::filesystem::copy_file(samples::path("sample.wav"), path, std::filesystem::copy_options::overwrite_existing);
  const auto file = tagcomp::MediaFile::open(path);
  EXPECT_TRUE(file && file->tags().text("TITLE") == "Sample title");
  std::filesystem::remove(path);
}

TEST(MemorySource, ReadsBytes)
{
  const Data data = samples::read("sample.flv");
  tagcomp::MemorySource source(data.data(), data.size());
  const auto file = tagcomp::MediaFile::open(source);
  ASSERT_TRUE(file);
  EXPECT_EQ(file->tags().text("TITLE"), "Sample title");
  char byte;
  EXPECT_FALSE(source.read(data.size(), &byte, 1));
}
