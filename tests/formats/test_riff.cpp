// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/riff.h"
#include "support/tagforms/id3.h"
#include "support/testfile.h"

using namespace build;
using namespace build::riff;

namespace {

const Data COVER = media(200);

Data id3Chunk(const Data &tag, const std::string &id = "id3 ") { return chunk(id, tag); }

}  // namespace

TEST(Wave, TheFieldsOfInfoHaveNames)
{
  const TestFile file(wav(fmt() + info({{"INAM", "Tone"}, {"IART", "Oscillator"}, {"IPRD", "Test Signals"}, {"IGNR", "Noise"}, {"ICRD", "2021-06-01"},
                                        {"ITRK", "7/12"}, {"ICMT", "A comment"}}) + data(64000)));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Wave);
  EXPECT_EQ(file.summary(), Summary().title("Tone").artist("Oscillator").album("Test Signals").genre("Noise").year(2021).track(7).duration(2000));
  EXPECT_EQ(file.text("COMMENT"), "A comment");
}

TEST(Wave, TheNumberOfTheTrackHasTwoNames)
{
  EXPECT_EQ(TestFile(wav(fmt() + info({{"IPRT", "4"}}) + data(320))).summary(), Summary().track(4).duration(10));
  EXPECT_EQ(TestFile(wav(fmt() + info({{"IPRT", "4"}, {"ITRK", "5"}}) + data(320))).summary(), Summary().track(5).duration(10));
}

TEST(Wave, TextIsUtf8OrLatin1)
{
  EXPECT_EQ(TestFile(wav(fmt() + info({{"INAM", "Caf\xE9"}}) + data(320))).text("TITLE"), "Caf\u00E9");
  EXPECT_EQ(TestFile(wav(fmt() + info({{"INAM", "Caf\u00E9"}}) + data(320))).text("TITLE"), "Caf\u00E9");
}

TEST(Wave, ACharacterThatIsNotAsciiCountsWhereverItIs)
{
  const auto titled = [](const std::string &title) { return TestFile(riff::wav(riff::fmt() + riff::info({{"INAM", title}}))).text("TITLE"); };
  for(std::size_t before = 0; before < 20; ++before) {
    SCOPED_TRACE(before);
    const std::string start(before, 'a');
    const std::string end(20 - before, 'z');
    EXPECT_EQ(titled(start + "\u00E9" + end), start + "\u00E9" + end);
    EXPECT_EQ(titled(start + "\xE9" + end), start + "\u00E9" + end) << "Latin-1";
    EXPECT_EQ(titled(start + '\0' + end), start) << "the end of the string";
  }
}

TEST(Wave, WhiteSpaceAroundTextIsLeftOut)
{
  const auto titled = [](const std::string &title) { return TestFile(riff::wav(riff::fmt() + riff::info({{"INAM", title}}))); };
  EXPECT_EQ(titled(" \t\u00A0\u2003Title\u3000of \u00E9\u2028\u3000\u00A0\r\n").text("TITLE"), "Title\u3000of \u00E9");
  EXPECT_EQ(titled("\u3000x\u3000").text("TITLE"), "x");
  EXPECT_EQ(titled("\u5168\u89D2").text("TITLE"), "\u5168\u89D2");
  EXPECT_TRUE(titled(" \u3000\u00A0 ").media->tags().empty()) << "nothing else is no value";
}

TEST(Wave, AnId3TagComesBeforeInfoFieldByField)
{
  TestFile file(wav(fmt() + data(32000) + info({{"INAM", "Info title"}, {"IART", "Info artist"}, {"IGNR", "Info genre"}}) +
                    id3Chunk(id3::tag(3, id3::text(3, "TIT2", "ID3 title") + id3::text(3, "TPE2", "ID3 album artist") + id3::text(3, "TPOS", "2/2") +
                                           id3::picture(3, 3, COVER)))));
  EXPECT_EQ(file.summary(), Summary().title("ID3 title").artist("Info artist").albumArtist("ID3 album artist").genre("Info genre").disc(2).duration(1000));
  EXPECT_EQ(file.cover(), COVER);
  // Both titles are there for whoever wants to see everything.
  const auto &all = file.media->tags();
  EXPECT_EQ(std::count_if(all.begin(), all.end(), [](const auto &tag) { return tag.name == "TITLE"; }), 2);
}

TEST(Wave, TheNameOfTheId3ChunkCanBeInCapitals)
{
  EXPECT_EQ(TestFile(wav(fmt() + data(320) + id3Chunk(id3::tag(4, id3::text(4, "TIT2", "Upper")), "ID3 "))).text("TITLE"), "Upper");
}

TEST(Wave, ACompressedFileIsTimedByItsSamples)
{
  Format mp3;
  mp3.tag = 0x55;
  mp3.channels = 2;
  mp3.sampleRate = 44100;
  mp3.byteRate = 12000;
  EXPECT_EQ(TestFile(wav(fmt(mp3) + fact(441000) + data(10000))).summary(), Summary().duration(10000));
  EXPECT_EQ(TestFile(wav(fmt(mp3) + data(24000))).summary(), Summary().duration(2000)) << "without a count, by the average rate";
}

TEST(Wave, SamplesTheSourceDoesNotGiveLeaveTheLengthOpen)
{
  Format mp3;
  mp3.tag = 0x55;
  mp3.byteRate = 1000;
  const Data bytes = wav(fmt(mp3) + fact(160000) + data(5000));
  const TestFile whole(bytes, exactReads());
  EXPECT_EQ(whole.summary(), Summary().duration(10000));
  const TestFile file(bytes, exactReads(), whole.source.reads.size() - 1);
  EXPECT_EQ(file.summary(), Summary()) << "the average rate would give 5000";
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Wave, PcmIsTimedByItsSizeWhateverFactSays)
{
  EXPECT_EQ(TestFile(wav(fmt() + fact(1) + data(48000))).summary(), Summary().duration(1500));
  Format extensible;
  extensible.subFormat = 1;
  EXPECT_EQ(TestFile(wav(fmt(extensible) + fact(1) + data(16000))).summary(), Summary().duration(500));
}

TEST(Wave, AFileThatWasCutOffIsTimedByWhatItHas)
{
  EXPECT_EQ(TestFile(wav(fmt() + data(32000, 0xFFFFFFFF))).summary(), Summary().duration(1000));
}

TEST(Wave, TheLongFormsHaveTheSizeInAChunkOfItsOwn)
{
  for(const std::string id : {"RF64", "BW64"}) {
    const TestFile file(build::riff::file("WAVE", ds64(64000) + fmt() + data(64000, 0xFFFFFFFF) + info({{"INAM", "Long take"}}), id, 0xFFFFFFFF));
    EXPECT_EQ(file.summary(), Summary().title("Long take").duration(2000)) << id;
  }
}

TEST(Wave, Rf64HasTheNumberOfSamplesThereAsWell)
{
  Format mp3;
  mp3.tag = 0x55;
  mp3.sampleRate = 44100;
  mp3.byteRate = 10000;
  const auto timed = [&](const Data &sizes, std::uint32_t samples, const std::string &id = "RF64") {
    return TestFile(build::riff::file("WAVE", sizes + fmt(mp3) + fact(samples) + data(20000, 0xFFFFFFFF), id, 0xFFFFFFFF)).summary();
  };
  const std::uint64_t many = (std::uint64_t {1} << 32) + 44100;
  EXPECT_EQ(timed(ds64(20000, many), 0xFFFFFFFF), Summary().duration(97392549));
  EXPECT_EQ(timed(ds64(20000, many), 441000), Summary().duration(10000)) << "a number that fits";
  EXPECT_EQ(timed(ds64(20000), 0xFFFFFFFF), Summary().duration(2000)) << "by the average rate, when nobody has said it";
  EXPECT_EQ(timed(chunk("ds64", le64(0) + le64(10000)), 0xFFFFFFFF), Summary().duration(1000)) << "a chunk that ends before it";
  EXPECT_EQ(timed(ds64(20000, many), 0xFFFFFFFF, "BW64"), Summary().duration(2000)) << "a dummy in BW64";
}

TEST(Wave, PaddingThatWasLeftOutDoesNotMatter)
{
  for(const bool pad : {true, false}) {
    const TestFile file(wav(fmt() + chunk("junk", zeros(3) + "x", {}, pad) + chunk("junk", "abc", {}, pad) + data(320) +
                            info({{"INAM", "Clip"}, {"IART", "Camera"}, {"IPRD", "Holiday"}}, pad)));
    EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").duration(10)) << "pad = " << pad;
  }
}

TEST(Wave, TheAudioIsNotRead)
{
  TestFile file(wav(fmt() + data(1000000) + info({{"INAM", "Digital Love"}}) + id3Chunk(id3::tag(3, id3::text(3, "TALB", "Discovery") + id3::picture(3, 3, COVER)))));
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").album("Discovery").duration(31250));
  EXPECT_EQ(file.cover(), COVER);
  EXPECT_EQ(file.source.reads.size(), 2U);
  EXPECT_FALSE(file.source.hasRead(file.data.size() / 2));
}

TEST(Wave, ALargeCoverIsOnlyReadWhenItIsAskedFor)
{
  const Data large = media(500000);
  TestFile file(wav(fmt() + data(320) + id3Chunk(id3::tag(3, id3::text(3, "TIT2", "Before") + id3::picture(3, 3, large) + id3::text(3, "TALB", "Behind")))));
  EXPECT_EQ(file.summary(), Summary().title("Before").album("Behind").duration(10));
  EXPECT_LT(file.source.bytesRead(), 200000U);
  EXPECT_EQ(file.media->cover()->size, large.size());
  EXPECT_EQ(file.cover(), large);
}

TEST(Wave, PaddingChunksEndTheWalk)
{
  Data padding;
  for(int i = 0; i < 2000; ++i)
    padding += chunk("JUNK", zeros(2));
  const TestFile file(wav(fmt() + data(32000) + padding + info({{"INAM", "Too far"}})), exactReads());
  EXPECT_EQ(file.summary(), Summary().duration(1000));
  EXPECT_LT(file.source.reads.size(), 200U);
}

TEST(Wave, TextStaysWhenTheSourceGivesUpOnTheTag)
{
  tagcomp::Options options;
  options.readSize = 4096;
  const TestFile file(wav(fmt() + data(100000) + info({{"INAM", "Kept title"}}) + chunk("JUNK", zeros(60000)) + id3Chunk(id3::tag(3, id3::text(3, "TALB", "Lost album")))),
                      options, 2);
  EXPECT_EQ(file.summary(), Summary().title("Kept title").duration(3125));
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Avi, TheFirstVideoStreamTimesTheFile)
{
  const TestFile file(avi(hdrl(avih(33367, 1) + strl("auds", 1, 44100, 1) + strl("vids", 1001, 30000, 1800)) +
                          info({{"INAM", "Clip"}, {"IART", "Camera"}, {"IPRD", "Holiday"}}) + movi(4096) + idx1(8)));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Avi);
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").duration(60060));
}

TEST(Avi, WithoutAStreamHeaderTheFramesTimeIt)
{
  EXPECT_EQ(TestFile(avi(hdrl(avih(40000, 250)) + movi(64))).summary(), Summary().duration(10000));
  EXPECT_EQ(TestFile(avi(hdrl(avih(40000, 250) + odml(1000)) + movi(64))).summary(), Summary().duration(40000)) << "OpenDML counts all of them";
}

TEST(Avi, InfoCanFollowTheVideoWhichIsNotRead)
{
  const TestFile file(avi(hdrl(avih(40000, 250)) + movi(1000000) + idx1(16) + info({{"INAM", "Clip"}, {"IART", "Camera"}})));
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").duration(10000));
  EXPECT_FALSE(file.source.hasRead(500000));
  EXPECT_EQ(file.source.reads.size(), 2U);
}

TEST(Avi, WhatFollowsTheFirstRiffChunkIsMoreVideo)
{
  const TestFile file(avi(hdrl(avih(40000, 25)) + movi(256)) + build::riff::file("AVIX", info({{"INAM", "Not of this file"}})));
  EXPECT_EQ(file.summary(), Summary().duration(1000));
}

TEST(Riff, OtherFormsAreNotRead)
{
  EXPECT_FALSE(TestFile(file("ACON", chunk("data", zeros(8)))));
  EXPECT_FALSE(TestFile("RIFF"));
}
