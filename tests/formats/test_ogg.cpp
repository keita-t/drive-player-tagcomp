// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/ogg.h"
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

/// The packet \p packet on pages of a stream that has begun, with \p size bytes on each, a multiple of 255.
Data onPages(std::uint32_t serial, const Data &packet, std::size_t size)
{
  Data out;
  std::uint32_t sequence = 1;
  for(std::size_t position = 0; position <= packet.size(); position += size) {
    PageOptions options;
    options.continued = position > 0;
    options.unfinished = packet.size() - position >= size;
    out += page(serial, sequence++, 0, {packet.substr(position, size)}, options);
  }
  return out;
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

TEST(Ogg, TheRestOfAPacketThatBeganUnseenIsNoComment)
{
  PageOptions rest;
  rest.continued = true;
  PageOptions unfinished = rest;
  unfinished.unfinished = true;
  const Data full = page(AUDIO, 5, 0, {media(510)}, unfinished);
  const Data last = page(AUDIO, 6, 0, {media(100)}, rest);
  const Data comment = vorbisComment({{"TITLE", "Title"}});
  // The packet that is not seen from its beginning takes one page, is cut off by the next packet, or goes on over several pages.
  for(const Data &lost : {last, full, full + last, full + full + full + last}) {
    const TestFile file(begin(AUDIO, vorbisHeader()) + lost + page(AUDIO, 7, 0, {comment}));
    EXPECT_EQ(file.text("TITLE"), "Title") << lost.size();
  }
  // The comment can begin on the page the other packet ends on, and go on itself.
  const Data together = page(AUDIO, 6, 0, {media(100), vorbisComment({{"TITLE", "Title"}, {"ARTIST", "Artist"}})}, rest);
  EXPECT_EQ(TestFile(begin(AUDIO, vorbisHeader()) + full + together).summary(), Summary().title("Title").artist("Artist"));
}

TEST(Ogg, ACommentCanGoOnOnAnyNumberOfPages)
{
  // Some writers put 4 KiB into a page and others as much as there can be.
  const Data image = media(500000);
  const Data packet = opusComment({{"TITLE", "Title"}, {"METADATA_BLOCK_PICTURE", picture(3, "image/jpeg", "", image)}, {"ARTIST", "Artist"}});
  for(const std::size_t pageSize : {16 * 255, 255 * 255}) {
    TestFile file(begin(AUDIO, opusHeader(0)) + onPages(AUDIO, packet, pageSize) + page(AUDIO, 1000, 48000, {MEDIA}));
    EXPECT_EQ(file.summary(), Summary().title("Title").artist("Artist").duration(1000)) << pageSize;
    EXPECT_EQ(file.cover(), image) << pageSize;
  }
}

TEST(Ogg, WhatIsNotAtTheBeginningIsLeftOut)
{
  constexpr std::uint64_t HEAD = 1024 * 1024;
  constexpr std::uint64_t REST = 65536 + 96 * 1024;  // Of the last read, and the end of the file, which has its length.

  // The fields before a large picture are there, and the ones behind it are not.
  const Data packet = theoraComment({{"TITLE", "Clip"}, {"METADATA_BLOCK_PICTURE", picture(3, "image/jpeg", "", media(3500000))}, {"ARTIST", "Camera"}});
  TestFile large(begin(VIDEO, theoraHeader(framesPerSecond(25))) + onPages(VIDEO, packet, 255 * 255) + page(VIDEO, 1000, theoraGranule(25, 0), {MEDIA}));
  EXPECT_EQ(large.summary(), Summary().title("Clip").duration(1000));
  EXPECT_EQ(large.media->tags().size(), 1U);
  EXPECT_EQ(large.cover(), "");
  EXPECT_LE(large.source.bytesRead(), HEAD + REST);

  // The comments of all streams have to be there.
  Data pages;
  for(std::uint32_t i = 0; i < 40; ++i)
    pages += begin(i, vorbisHeader());
  for(std::uint32_t i = 0; i < 40; ++i)
    pages += page(i, 1, 0, {vorbisComment({{"TITLE", std::string(31900, 'x')}})});
  const TestFile many(pages);
  EXPECT_EQ(many.media->tags().size(), 32U);
  EXPECT_LE(many.source.bytesRead(), HEAD + REST);
}

TEST(Ogg, TheBeginningThatIsReadCanBeLarger)
{
  const Data image = media(5000000);
  const Data packet = opusComment({{"METADATA_BLOCK_PICTURE", picture(3, "image/jpeg", "", image)}, {"TITLE", "Title"}});
  for(const std::size_t pageSize : {16 * 255, 255 * 255}) {
    const Data data = begin(AUDIO, opusHeader(0)) + onPages(AUDIO, packet, pageSize) + page(AUDIO, 10000, 48000, {MEDIA});
    tagcomp::Options options;
    options.maxTagSize = 8 * 1024 * 1024;
    TestFile file(data, options);
    EXPECT_EQ(file.summary(), Summary().title("Title").duration(1000)) << pageSize;
    EXPECT_EQ(file.cover(), image) << pageSize;
    EXPECT_EQ(TestFile(data).summary(), Summary().duration(1000)) << pageSize;
  }
}

TEST(Ogg, AFileIsReadHoweverLittleIsReadOfIt)
{
  // Theora needs more bytes than Vorbis to be known. Either can come first, and either can be the longer one.
  const Data video = begin(VIDEO, theoraHeader(framesPerSecond(25)));
  const Data audio = begin(AUDIO, vorbisHeader());
  const Data comments = page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Clip"}})}) + page(AUDIO, 1, 0, {vorbisComment({{"ALBUM", "Holiday"}})});
  const Data videoIsLonger = page(AUDIO, 2, 44100, {MEDIA}) + page(VIDEO, 2, theoraGranule(50, 0), {MEDIA});
  const Data audioIsLonger = page(VIDEO, 2, theoraGranule(25, 0), {MEDIA}) + page(AUDIO, 2, 44100 * 2, {MEDIA});
  for(const Data &data : {video + audio + comments + videoIsLonger, video + audio + comments + audioIsLonger, audio + video + comments + videoIsLonger,
                          audio + video + comments + audioIsLonger}) {
    const Summary whole = Summary().title("Clip").album("Holiday").duration(2000);
    EXPECT_EQ(TestFile(data).summary(), whole);
    for(std::size_t size = 0; size < 400; ++size) {
      tagcomp::Options options;
      options.maxTagSize = size;
      const TestFile file(data, options);
      ASSERT_TRUE(file) << size;
      const auto duration = file.media->duration();
      ASSERT_TRUE(!duration || duration->count() == 2000) << size << ": the length of one stream is not that of the file";
      EXPECT_TRUE(file.text("TITLE").empty() || file.text("TITLE") == "Clip") << size;
      EXPECT_TRUE(file.text("ALBUM").empty() || file.text("ALBUM") == "Holiday") << size;
    }
  }
}

TEST(Ogg, APageWithAWrongChecksumDoesNotTimeTheFile)
{
  PageOptions wrong;
  wrong.wrongChecksum = true;
  const TestFile file(begin(VIDEO, theoraHeader(framesPerSecond(25))) + page(VIDEO, 1, 0, {theoraComment()}) + page(VIDEO, 2, theoraGranule(100, 0), {MEDIA}) +
                      page(VIDEO, 3, theoraGranule(900, 0), {MEDIA}, wrong));
  EXPECT_EQ(file.summary(), Summary().duration(4000));
}

TEST(Ogg, BytesThatLookLikePagesAreNotCheckedForever)
{
  // Each of these seems to begin a page that has most of the others inside.
  Data lookalikes;
  while(lookalikes.size() < 96 * 1024)
    lookalikes += "OggS" + zeros(22) + byte(255) + Data(4, '\xFF');
  const Data start = begin(VIDEO, theoraHeader(framesPerSecond(25))) + page(VIDEO, 1, 0, {theoraComment({{"TITLE", "Title"}})});
  const Data last = page(VIDEO, 2, theoraGranule(100, 0), {MEDIA});
  EXPECT_EQ(TestFile(start + lookalikes.substr(0, 3100) + last).summary(), Summary().title("Title").duration(4000)) << "a few of them do not matter";
  EXPECT_EQ(TestFile(start + lookalikes + last).summary(), Summary().title("Title"));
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
  tagcomp::Picture changed = back;
  changed.size = 1;
  EXPECT_EQ(file.image(changed), "png") << "a program that changes the size gets the same image";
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
