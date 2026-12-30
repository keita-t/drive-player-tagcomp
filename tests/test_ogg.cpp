// SPDX-License-Identifier: LGPL-2.1-only
#include <gtest/gtest.h>

#include "support/ogg.h"
#include "support/testfile.h"

using namespace build;
using namespace build::ogg;

namespace {

constexpr std::uint32_t VIDEO = 0x1234;
constexpr std::uint32_t AUDIO = 0x5678;

const Data MEDIA = media(2000);

/// The first page of a stream.
Data begin(std::uint32_t serial, const Data &header)
{
  PageOptions options;
  options.beginsStream = true;
  return page(serial, 0, 0, {header}, options);
}

Theora framesPerSecond(std::uint32_t numerator, std::uint32_t denominator = 1)
{
  Theora theora;
  theora.numerator = numerator;
  theora.denominator = denominator;
  return theora;
}

}  // namespace

TEST(Ogg, TheoraHasEveryFieldAndIsTimedByItsFrames)
{
  const TestFile file(begin(VIDEO, theoraHeader(framesPerSecond(30000, 1001))) +
                      page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Clip"}, {"ARTIST", "Camera"}, {"ALBUM", "Holiday"}, {"ALBUMARTIST", "Family"}, {"GENRE", "Home video"},
                                                        {"DATE", "2019-08-01"}, {"TRACKNUMBER", "2"}, {"DISCNUMBER", "1"}})}) +
                      page(VIDEO, 2, theoraGranule(1798, 2), {MEDIA}));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Ogg);
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").albumArtist("Family").genre("Home video").year(2019).track(2).disc(1).duration(60060));
}

TEST(Ogg, OtherWordsForAFieldAreUnderstood)
{
  const TestFile file(begin(AUDIO, vorbisHeader()) + page(AUDIO, 1, 0, {vorbisComment({{"Album Artist", "Various"}, {"year", "2004"}, {"Conductor", "Somebody"}})}));
  EXPECT_EQ(file.summary(), Summary().albumArtist("Various").year(2004));
  EXPECT_EQ(file.text("conductor"), "Somebody");
}

TEST(Ogg, OggMediaVideoIsReadThroughAHeaderOfItsOwn)
{
  const TestFile file(begin(VIDEO, oggMediaVideoHeader(15)) + begin(AUDIO, vorbisHeader()) +
                      page(VIDEO, 1, 0, {oggMediaComment({{"TITLE", "Clip"}, {"ARTIST", "Camera"}, {"DATE", "2004"}})}) +
                      page(AUDIO, 1, 0, {vorbisComment({{"TITLE", "Sound"}, {"ALBUM", "Holiday"}}), zeros(40)}) + page(VIDEO, 2, 89, {MEDIA}) + page(AUDIO, 2, 44100 * 5, {MEDIA}));
  // The last of 90 pictures has the number 89.
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").year(2004).duration(6000));
}

TEST(Ogg, OggMediaAudioCountsSamples)
{
  // At 1000 samples a second, one too many would show.
  const TestFile file(begin(AUDIO, oggMediaAudioHeader(1000)) +
                      page(AUDIO, 1, 0, {oggMediaComment({{"TITLE", "Song"}, {"TRACKNUMBER", "3/12"}, {"DISCNUMBER", "2/2"}})}) + page(AUDIO, 2, 2500, {MEDIA}));
  EXPECT_EQ(file.summary(), Summary().title("Song").track(3).disc(2).duration(2500));
}

TEST(Ogg, OldTheoraCountsFramesFromZero)
{
  Theora theora = framesPerSecond(25);
  theora.version = 0x030200;
  EXPECT_EQ(TestFile(begin(VIDEO, theoraHeader(theora)) + page(VIDEO, 1, 0, {theoraComment()}) + page(VIDEO, 2, theoraGranule(249, 0), {MEDIA})).summary(), Summary().duration(10000));
}

TEST(Ogg, TheCommentOfTheVideoComesFirst)
{
  const TestFile file(begin(AUDIO, vorbisHeader()) + begin(VIDEO, theoraHeader()) + page(AUDIO, 1, 0, {vorbisComment({{"TITLE", "Audio title"}, {"ALBUM", "Audio album"}})}) +
                      page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Video title"}, {"ARTIST", "Video artist"}})}));
  EXPECT_EQ(file.summary(), Summary().title("Video title").artist("Video artist").album("Audio album"));
}

TEST(Ogg, TheLongestStreamTimesTheFile)
{
  const TestFile file(begin(VIDEO, theoraHeader(framesPerSecond(25))) + begin(AUDIO, vorbisHeader(48000)) + page(VIDEO, 1, 0, {theoraComment()}) +
                      page(AUDIO, 1, 0, {vorbisComment()}) + page(VIDEO, 2, theoraGranule(250, 0), {MEDIA}) + page(AUDIO, 2, 528000, {MEDIA}));
  EXPECT_EQ(file.summary(), Summary().duration(11000));
}

TEST(Ogg, TheAudioCodecsCountInTheirOwnWay)
{
  const auto timed = [](const Data &header, const Data &comment, std::int64_t granule) {
    return TestFile(begin(AUDIO, header) + page(AUDIO, 1, 0, {comment}) + page(AUDIO, 2, granule, {MEDIA})).summary();
  };
  const Fields fields {{"ARTIST", "Voice"}};
  EXPECT_EQ(timed(opusHeader(3840), opusComment(fields), 483840), Summary().artist("Voice").duration(10000));
  EXPECT_EQ(timed(flacHeader(96000), flacComment(fields), 960000), Summary().artist("Voice").duration(10000));
  EXPECT_EQ(timed(speexHeader(16000), comment(fields), 160000), Summary().artist("Voice").duration(10000));
}

TEST(Ogg, ACommentCanGoOnOnTheNextPage)
{
  const Data packet = theoraComment({{"TITLE", "Long"}, {"DESCRIPTION", std::string(700, 'x')}});
  PageOptions first;
  first.unfinished = true;
  PageOptions second;
  second.continued = true;
  const TestFile file(begin(VIDEO, theoraHeader()) + page(VIDEO, 1, -1, {packet.substr(0, 510)}, first) + page(VIDEO, 2, 0, {packet.substr(510)}, second));
  EXPECT_EQ(file.text("TITLE"), "Long");
  EXPECT_EQ(file.text("DESCRIPTION").size(), 700U);
}

TEST(Ogg, ACommentThatIsTooLargeIsReadAsFarAsItMayBe)
{
  tagcomp::Options options;
  options.maxTextSize = 128;
  const TestFile file(begin(VIDEO, theoraHeader(framesPerSecond(25))) +
                      page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Clip"}, {"DESCRIPTION", std::string(200, 'x')}, {"ARTIST", "Camera"}})}) +
                      page(VIDEO, 2, theoraGranule(25, 0), {MEDIA}), options);
  EXPECT_EQ(file.summary(), Summary().title("Clip").duration(1000));
  EXPECT_EQ(file.media->tags().size(), 1U);
}

TEST(Ogg, TheCommentsOfAllStreamsHaveALimit)
{
  tagcomp::Options options;
  options.maxTextSize = 128;
  Data headers;
  Data comments;
  for(std::uint32_t i = 0; i < 24; ++i) {
    headers += begin(i, vorbisHeader());
    comments += page(i, 1, 0, {vorbisComment({{"TITLE", std::string(94, 'x')}})});
  }
  EXPECT_EQ(TestFile(headers + comments).media->tags().size(), 24U);
  EXPECT_EQ(TestFile(headers + comments, options).media->tags().size(), 16U) << "16 times as much as one can have";
}

TEST(Ogg, APageWithAWrongChecksumDoesNotTimeTheFile)
{
  PageOptions wrong;
  wrong.wrongChecksum = true;
  const TestFile file(begin(VIDEO, theoraHeader(framesPerSecond(25))) + page(VIDEO, 1, 0, {theoraComment()}) + page(VIDEO, 2, theoraGranule(100, 0), {MEDIA}) +
                      page(VIDEO, 3, theoraGranule(900, 0), {MEDIA}, wrong));
  EXPECT_EQ(file.summary(), Summary().duration(4000));
}

TEST(Ogg, AChainOfFilesHasNoLength)
{
  constexpr std::uint32_t NEXT = 0x9ABC;
  const TestFile file(begin(VIDEO, theoraHeader()) + page(VIDEO, 1, 0, {theoraComment({{"TITLE", "First"}})}) + page(VIDEO, 2, theoraGranule(200, 0), {MEDIA}) +
                      begin(NEXT, theoraHeader()) + page(NEXT, 1, 0, {theoraComment({{"TITLE", "Second"}})}) + page(NEXT, 2, theoraGranule(75, 0), {MEDIA}));
  EXPECT_EQ(file.summary(), Summary().title("First"));
}

TEST(Ogg, StreamsOfOtherCodecsAreLeftOut)
{
  const TestFile file(begin(0x99, "fishead" + zeros(57)) + begin(VIDEO, theoraHeader()) + page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Beside a skeleton"}})}));
  EXPECT_EQ(file.summary(), Summary().title("Beside a skeleton"));
}

TEST(Ogg, ACommentCanHavePictures)
{
  const Data image = media(1000);
  TestFile file(begin(AUDIO, vorbisHeader()) + page(AUDIO, 1, 0, {vorbisComment({{"METADATA_BLOCK_PICTURE", picture(4, "image/png", "The back", "png")},
                                                                                 {"metadata_block_picture", picture(3, "image/jpeg", "", image)}, {"TITLE", "Title"}})}));
  EXPECT_EQ(file.media->tags().size(), 1U) << "they are no text";
  EXPECT_EQ(file.cover(), image);
  ASSERT_EQ(file.media->pictures().size(), 2U);
  const tagcomp::Picture back = file.media->pictures()[0];
  EXPECT_EQ(back.type, tagcomp::PictureType::BackCover);
  EXPECT_EQ(back.mimeType, "image/png");
  EXPECT_EQ(back.description, "The back");
  EXPECT_EQ(file.image(back), "png");
}

TEST(Ogg, WhatIsNoPictureIsLeftOut)
{
  TestFile file(begin(AUDIO, vorbisHeader()) + page(AUDIO, 1, 0, {vorbisComment({{"METADATA_BLOCK_PICTURE", "AAAAAw=="}, {"METADATA_BLOCK_PICTURE", "no base64!"},
                                                                                       {"METADATA_BLOCK_PICTURE", picture(3, "-->", "", "https://example.com/cover.jpg")},
                                                                                       {"METADATA_BLOCK_PICTURE", picture(3, "image/jpeg", "", "")}, {"COVERART", "AAAA"}})}));
  EXPECT_EQ(file.media->tags().size(), 0U);
  EXPECT_TRUE(file.media->pictures().empty());
}

TEST(Ogg, TheMediaIsNotRead)
{
  Data pages = begin(VIDEO, theoraHeader()) + begin(AUDIO, vorbisHeader()) + page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Clip"}})}) + page(AUDIO, 1, 0, {vorbisComment()});
  for(std::uint32_t i = 2; i < 200; ++i)
    pages += page(VIDEO, i, theoraGranule(i * 15, 0), {media(3000)}) + page(AUDIO, i, i * 1024, {media(600)});
  const TestFile file(pages);
  EXPECT_EQ(file.summary(), Summary().title("Clip").duration(199 * 15 * 40));
  EXPECT_EQ(file.source.reads.size(), 2U);
  EXPECT_FALSE(file.source.hasRead(file.data.size() / 2));
}

TEST(Ogg, AStreamThatNeverHasACommentEndsTheWalk)
{
  Data pages = begin(VIDEO, theoraHeader());
  for(std::uint32_t i = 1; i <= 2000; ++i)
    pages += page(VIDEO, i, -1, {});
  const TestFile file(pages, exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 250U);
}
