// SPDX-License-Identifier: Apache-2.0
//
// ID3v2 tags have no file of their own among the formats of the library, so these are read from WAV files.
#include <gtest/gtest.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "support/id3.h"
#include "support/riff.h"
#include "support/testfile.h"

using namespace build;
using namespace build::id3;

namespace {

Data wavWith(const Data &tag) { return riff::wav(riff::fmt() + riff::data(320) + riff::chunk("id3 ", tag)); }

/// The summary of a file that says nothing but its length, plus what a test expects.
Summary expected() { return Summary().duration(10); }

const Data COVER = media(300);

}  // namespace

TEST(Id3v2, EveryVersionHasTheSameFields)
{
  const std::vector<std::vector<std::string>> names {
    {"TT2", "TP1", "TAL", "TP2", "TCO", "TYE", "TRK", "TPA"},
    {"TIT2", "TPE1", "TALB", "TPE2", "TCON", "TYER", "TRCK", "TPOS"},
    {"TIT2", "TPE1", "TALB", "TPE2", "TCON", "TDRC", "TRCK", "TPOS"},
  };
  const std::vector<std::string> values {"Digital Love", "Daft Punk", "Discovery", "Various", "Electronic", "2001-03-12", "3/14", "1/2"};
  for(int version = 2; version <= 4; ++version) {
    Data frames;
    for(std::size_t i = 0; i < values.size(); ++i)
      frames += text(version, names[static_cast<std::size_t>(version - 2)][i], values[i]);
    TagOptions options;
    options.padding = 64;
    TestFile file(wavWith(tag(version, frames + picture(version, 3, COVER), options)));
    EXPECT_EQ(file.summary(), expected().title("Digital Love").artist("Daft Punk").album("Discovery").albumArtist("Various").genre("Electronic")
                                .year(2001).track(3).disc(1)) << "version " << version;
    EXPECT_EQ(file.cover(), COVER) << "version " << version;
    EXPECT_EQ(file.media->cover()->mimeType, "image/jpeg") << "version " << version;
  }
}

TEST(Id3v2, AFooterIsNoFrame)
{
  TagOptions options;
  options.footer = true;
  EXPECT_EQ(TestFile(wavWith(tag(4, text(4, "TIT2", "Title"), options))).summary(), expected().title("Title"));
}

TEST(Id3v2, TextHasFourEncodings)
{
  EXPECT_EQ(TestFile(wavWith(tag(4, text(4, "TIT2", "Caf\u00E9", Latin1)))).text("TITLE"), "Caf\u00E9");
  for(const Encoding encoding : {Utf16, Utf16Be, Utf8})
    EXPECT_EQ(TestFile(wavWith(tag(4, text(4, "TIT2", "\u6771\u4EAC \U0001F3B5", encoding)))).text("TITLE"), "\u6771\u4EAC \U0001F3B5") << encoding;
}

TEST(Id3v2, AFrameCanHaveSeveralValues)
{
  const TestFile file(wavWith(tag(4, text(4, "TPE1", std::string(" \0Daft Punk\0Romanthony", 22)))));
  EXPECT_EQ(file.text("ARTIST"), "Daft Punk");
  EXPECT_EQ(file.media->tags().values("ARTIST"), (std::vector<std::string> {"Daft Punk", "Romanthony"}));
}

TEST(Id3v2, OneByteOrderMarkCountsForAllValues)
{
  const Data frames = frame(4, "TPE1", byte(Utf16) + "\xFF\xFE" + utf16le("One") + zeros(2) + utf16le("Two"));
  EXPECT_EQ(TestFile(wavWith(tag(4, frames))).media->tags().values("ARTIST"), (std::vector<std::string> {"One", "Two"}));
}

TEST(Id3v2, BlankTextIsAbsentAndTheFirstFrameCounts)
{
  const TestFile file(wavWith(tag(3, text(3, "TIT2", "   ") + text(3, "TALB", "First") + text(3, "TALB", "Second"))));
  EXPECT_EQ(file.summary(), expected().album("First"));
}

TEST(Id3v2, GenresAreNames)
{
  const std::vector<std::pair<std::string, std::string>> genres {
    {"(17)", "Rock"}, {"17", "Rock"}, {"(17)Krautrock", "Krautrock"}, {"(17)(18)", "Rock"}, {"RX", "Remix"}, {"(CR)", "Cover"},
    {"((Parenthesised)", "(Parenthesised)"}, {"Electronic", "Electronic"}, {"(999)", ""}, {"(0)", "Blues"}, {"191", "Psybient"}, {"192", ""},
  };
  for(const auto &[written, name] : genres)
    EXPECT_EQ(TestFile(wavWith(tag(3, text(3, "TCON", written)))).text("GENRE"), name) << written;
}

TEST(Id3v2, TheReleaseIsTheYearIfNothingElseIs)
{
  EXPECT_EQ(TestFile(wavWith(tag(4, text(4, "TDRL", "2004") + text(4, "TDRC", "2001")))).media->tags().year(), 2001);
  EXPECT_EQ(TestFile(wavWith(tag(4, text(4, "TDRL", "2004")))).media->tags().year(), 2004);
}

TEST(Id3v2, FramesOfUsersAreCalledWhatTheUserCalledThem)
{
  const TestFile file(wavWith(tag(4, frame(4, "TXXX", byte(Utf8) + std::string("Album Artist\0Various", 20)) + frame(4, "TXXX", byte(Utf8) + std::string("Mood\0Calm", 9)) +
                                        frame(4, "COMM", byte(Utf8) + "eng" + std::string("\0A comment", 10)) +
                                        frame(4, "COMM", byte(Utf8) + "eng" + std::string("iTunNORM\0 0000", 14)))));
  EXPECT_EQ(file.text("ALBUMARTIST"), "Various");
  EXPECT_EQ(file.text("MOOD"), "Calm");
  EXPECT_EQ(file.text("COMMENT"), "A comment");
  EXPECT_EQ(file.media->tags().values("COMMENT").size(), 1U) << "iTunes keeps numbers in comments of its own";
  EXPECT_EQ(file.media->tags().find("COMMENT")->language, "eng");
}

TEST(Id3v2, TheFrontCoverIsPreferred)
{
  TestFile file(wavWith(tag(3, picture(3, 4, "back") + picture(3, 3, "front"))));
  EXPECT_EQ(file.cover(), "front");
  ASSERT_EQ(file.media->pictures().size(), 2U);
  EXPECT_EQ(file.media->pictures()[0].type, tagcomp::PictureType::BackCover);
  EXPECT_EQ(TestFile(wavWith(tag(3, picture(3, 0, "first") + picture(3, 4, "back")))).cover(), "first");
}

TEST(Id3v2, TheDescriptionOfAPictureCanHaveAnyEncoding)
{
  for(const Encoding encoding : {Latin1, Utf16, Utf16Be, Utf8}) {
    PictureOptions options;
    options.description = "Front";
    options.encoding = encoding;
    TestFile file(wavWith(tag(4, picture(4, 3, COVER, options))));
    EXPECT_EQ(file.cover(), COVER) << encoding;
    EXPECT_EQ(file.media->cover()->description, "Front") << encoding;
  }
}

TEST(Id3v2, ALinkIsNoPicture)
{
  PictureOptions options;
  options.mimeType = "-->";
  EXPECT_TRUE(TestFile(wavWith(tag(3, picture(3, 3, "http://example.com/c.jpg", options)))).media->pictures().empty());
  EXPECT_TRUE(TestFile(wavWith(tag(2, picture(2, 3, "http://example.com/c.jpg", options)))).media->pictures().empty());
}

TEST(Id3v2, MediaTypesAreSpelledOut)
{
  for(const auto &[written, type] : std::vector<std::pair<std::string, std::string>> {{"image/jpg", "image/jpeg"}, {"PNG", "image/png"}, {"image/", ""}, {"", ""}}) {
    PictureOptions options;
    options.mimeType = written;
    TestFile file(wavWith(tag(4, picture(4, 3, COVER, options))));
    ASSERT_NE(file.media->cover(), nullptr) << written;
    EXPECT_EQ(file.media->cover()->mimeType, type) << written;
  }
}

TEST(Id3v2, UnsynchronisationIsUndone)
{
  const Data image = bytes({0xFF, 0xE0, 0xFF, 0x00, 0x42});
  TagOptions options;
  options.flags = 0x80;
  TestFile whole(wavWith(tag(3, unsynchronised(text(3, "TIT2", "Unsynchronised") + picture(3, 3, image)), options)));
  EXPECT_EQ(whole.text("TITLE"), "Unsynchronised");
  EXPECT_EQ(whole.cover(), image);

  TestFile single(wavWith(tag(4, frame(4, "APIC", unsynchronised(pictureContent(4, 3, image)), 0x02))));
  EXPECT_EQ(single.cover(), image);
}

TEST(Id3v2, EveryPictureOfAnUnsynchronisedTagIsRead)
{
  // Two zeros behind an FF, of which one belongs to the image, and an FF at the end.
  const std::vector<Data> images {bytes({0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x01}), Data(1000, '\xFF'), "image" + byte(0xFF)};
  Data frames;
  for(const Data &image : images)
    frames += picture(3, 4, image);
  TagOptions options;
  options.flags = 0x80;
  TestFile file(wavWith(tag(3, unsynchronised(frames), options)));
  const std::vector<tagcomp::Picture> pictures = file.media->pictures();
  ASSERT_EQ(pictures.size(), images.size());
  for(std::size_t i = 0; i < images.size(); ++i) {
    EXPECT_EQ(pictures[i].size, images[i].size());
    EXPECT_EQ(file.image(pictures[i]), images[i]) << i;
    EXPECT_EQ(file.image(pictures[i]), images[i]) << "a second time";
  }
}

TEST(Id3v2, NothingAroundAnImageThatWasDecodedIsGiven)
{
  const Data image = bytes({0xFF, 0x00, 0x42, 0x43});
  TagOptions options;
  options.flags = 0x80;
  TestFile file(wavWith(tag(3, unsynchronised(picture(3, 3, image)) + zeros(100), options)));
  tagcomp::Picture cover = *file.media->cover();
  for(const std::uint64_t size : {0, 2, 20}) {
    cover.size = size;
    EXPECT_EQ(file.image(cover), image) << "a program that changes the size gets the same image";
  }
}

TEST(Id3v2, TextThatIsTooLargeIsAbsentHoweverItIsWritten)
{
  tagcomp::Options limited;
  limited.maxTagSize = 128;
  const std::string large(200, 'x');
  TagOptions unsynchronisation;
  unsynchronisation.flags = 0x80;
  // As it is, unsynchronised as a whole, and frame by frame.
  const auto plain = [](const std::string &id, const std::string &value) { return text(3, id, value); };
  const auto single = [](const std::string &id, const std::string &value) { return frame(4, id, byte(Utf8) + value, 0x02); };
  const std::vector<std::function<Data(const std::vector<std::pair<std::string, std::string>> &)>> writers {
    [&](const auto &fields) { Data frames; for(const auto &[id, value] : fields) frames += plain(id, value); return tag(3, frames); },
    [&](const auto &fields) { Data frames; for(const auto &[id, value] : fields) frames += plain(id, value); return tag(3, frames, unsynchronisation); },
    [&](const auto &fields) { Data frames; for(const auto &[id, value] : fields) frames += single(id, value); return tag(4, frames); },
  };
  for(std::size_t i = 0; i < writers.size(); ++i) {
    SCOPED_TRACE(i);
    EXPECT_EQ(TestFile(wavWith(writers[i]({{"TIT2", large}, {"TALB", "Album"}})), limited).summary(), expected().album("Album"));
    // The format of the audio counts as well, and 16 times the limit is enough for 20 of these with it.
    const std::vector<std::pair<std::string, std::string>> many(100, {"TPE1", std::string(99, 'x')});
    EXPECT_EQ(TestFile(wavWith(writers[i](many)), limited).media->tags().size(), 20U);
  }
}

TEST(Id3v2, AnUnsynchronisedFrameThatIsTooLargeIsNotRead)
{
  const Data data = wavWith(tag(4, frame(4, "USLT", byte(Utf8) + "eng" + zeros(1) + std::string(2000000, 'x'), 0x02) + text(4, "TIT2", "Behind it")));
  const TestFile file(data);
  EXPECT_EQ(file.summary(), expected().title("Behind it"));
  EXPECT_LT(file.source.bytesRead(), 200000U);
}

TEST(Id3v2, AnExtendedHeaderIsSkipped)
{
  TagOptions options;
  options.flags = 0x40;
  options.extendedHeader = be32(6) + zeros(6);
  EXPECT_EQ(TestFile(wavWith(tag(3, text(3, "TIT2", "Three"), options))).text("TITLE"), "Three");
  options.extendedHeader = be32(6) + bytes({1, 0});
  EXPECT_EQ(TestFile(wavWith(tag(4, text(4, "TIT2", "Four"), options))).text("TITLE"), "Four");
}

TEST(Id3v2, WhatFlagsPutBeforeAFrameIsSkipped)
{
  EXPECT_EQ(TestFile(wavWith(tag(3, frame(3, "TIT2", bytes({9, Utf8}) + "Grouped", 0x20)))).text("TITLE"), "Grouped");
  EXPECT_EQ(TestFile(wavWith(tag(4, frame(4, "TIT2", bytes({9, 0, 0, 0, 9, Utf8}) + "Indicated", 0x41)))).text("TITLE"), "Indicated");
}

TEST(Id3v2, CompressedAndEncryptedFramesAreLeftOut)
{
  const TestFile file(wavWith(tag(3, frame(3, "TIT2", be32(9) + byte(Utf8) + "zipped", 0x80) + frame(3, "TALB", bytes({1, Utf8}) + "secret", 0x40) + text(3, "TPE1", "Plain"))));
  EXPECT_EQ(file.summary(), expected().artist("Plain"));
}

TEST(Id3v2, AFrameThatDoesNotFitEndsTheFrames)
{
  Data tooLong = frame(3, "TALB", "x");
  tooLong[7] = 0x7F;
  EXPECT_EQ(TestFile(wavWith(tag(3, text(3, "TIT2", "Kept") + tooLong))).summary(), expected().title("Kept"));
}

TEST(Id3v2, NamesOfVersion22AreReadInVersion23)
{
  const Data frames = "TT2 " + be32(6) + zeros(2) + byte(Utf8) + "Title" + "TP1" + zeros(1) + be32(7) + zeros(2) + byte(Utf8) + "Artist";
  EXPECT_EQ(TestFile(wavWith(tag(3, frames))).summary(), expected().title("Title").artist("Artist"));
}

TEST(Id3v2, OtherTagsAreNotRead)
{
  EXPECT_EQ(TestFile(wavWith("not a tag at all")).summary(), expected());
  EXPECT_EQ(TestFile(wavWith(tag(5, text(4, "TIT2", "Future")))).summary(), expected());
  TagOptions compressed;
  compressed.flags = 0x40;
  EXPECT_EQ(TestFile(wavWith(tag(2, text(2, "TT2", "Compressed"), compressed))).summary(), expected());
  Data invalid = tag(3, text(3, "TIT2", "Title"));
  invalid[6] = static_cast<char>(0x80);
  EXPECT_EQ(TestFile(wavWith(invalid)).summary(), expected()) << "a byte of the size has more than 7 bits";
}
