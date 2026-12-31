// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/wave64.h"
#include "support/tagforms/id3.h"
#include "support/testfile.h"

using namespace build;
using namespace build::wave64;

TEST(Wave64, TheSummaryHasTheFieldsOfInfoInUtf16)
{
  const TestFile file(wave64::file(fmt() + data(64001) +
                                   summary({{"INAM", "\u5922\u306E\u97F3"}, {"IART", "Oscillator"}, {"IPRD", "Test Signals"}, {"IGNR", "Noise"}, {"ICRD", "2021-06-01"}, {"ITRK", "7"},
                                            {"IXYZ", "Something"}, {"INAM", "Another"}})));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Wave64);
  EXPECT_EQ(file.summary(), Summary().title("\u5922\u306E\u97F3").artist("Oscillator").album("Test Signals").genre("Noise").year(2021).track(7).duration(2000));
  EXPECT_EQ(file.media->tags().size(), 7U) << "the first of two fields with the same name counts";
  EXPECT_EQ(file.media->tags()[0].form, tagcomp::TagForm::Wave64Summary);
  EXPECT_EQ(file.media->tags()[0].nativeName, "INAM");
  EXPECT_EQ(file.media->tags()[6].name, "");
  EXPECT_EQ(file.media->tags()[6].nativeName, "IXYZ");
}

TEST(Wave64, TheChunksOfWavAreReadUnderTheirGuids)
{
  const Data cover = media(200);
  // The chunks of a list have the headers of RIFF.
  const Data info = riff::info({{"INAM", "Info title"}, {"IART", "Info artist"}, {"IGNR", "Info genre"}}).substr(8);
  TestFile file(wave64::file(fmt() + data(32000) + summary({{"INAM", "Summary title"}, {"IART", "Summary artist"}, {"IPRD", "Summary album"}, {"IGNR", "Summary genre"}}) +
                             chunk(listGuid(), info) +
                             chunk(guid("id3 "), id3::tag(3, id3::text(3, "TIT2", "ID3 title") + id3::text(3, "TPOS", "2/2") + id3::picture(3, 3, cover)))));
  EXPECT_EQ(file.summary(), Summary().title("ID3 title").artist("Info artist").album("Summary album").genre("Info genre").disc(2).duration(1000));
  EXPECT_EQ(file.cover(), cover);
}

TEST(Wave64, ACompressedFileIsTimedByItsSamples)
{
  riff::Format mp3;
  mp3.tag = 0x55;
  mp3.sampleRate = 44100;
  mp3.byteRate = 12000;
  EXPECT_EQ(TestFile(wave64::file(wave64::fmt(mp3) + chunk(guid("fact"), le64(441000)) + data(10000))).summary(), Summary().duration(10000));
  const std::uint64_t many = (std::uint64_t {1} << 32) + 44100;
  EXPECT_EQ(TestFile(wave64::file(wave64::fmt(mp3) + chunk(guid("fact"), le64(many)) + data(10000))).summary(), Summary().duration(97392549));
}

TEST(Wave64, TheAudioIsNotRead)
{
  const TestFile file(wave64::file(fmt() + data(1000000) + summary({{"INAM", "Title"}})));
  EXPECT_EQ(file.summary(), Summary().title("Title").duration(31250));
  EXPECT_EQ(file.source.reads.size(), 2U);
  EXPECT_FALSE(file.source.hasRead(file.data.size() / 2));
}

TEST(Wave64, ASizeThatWasNeverFilledInIsThatOfTheRest)
{
  for(const std::uint64_t stated : {std::uint64_t {0}, UINT64_MAX, std::uint64_t {1} << 63})
    EXPECT_EQ(TestFile(wave64::file(fmt() + data(32000, stated))).summary(), Summary().duration(1000)) << stated;
  EXPECT_EQ(TestFile(wave64::file(chunk(guid("junk"), {}, 0) + fmt() + data(32000))).summary(), Summary()) << "no other chunk is without a size";
}

TEST(Wave64, OtherChunksAreSkippedButNotForever)
{
  const Data unknown = chunk(media(16), zeros(3));
  EXPECT_EQ(TestFile(wave64::file(unknown + chunk(guid("junk"), zeros(9)) + fmt() + data(320))).summary(), Summary().duration(10));
  Data padding;
  for(int i = 0; i < 2000; ++i)
    padding += unknown;
  const TestFile file(wave64::file(fmt() + data(32000) + padding + summary({{"INAM", "Too far"}})), exactReads());
  EXPECT_EQ(file.summary(), Summary().duration(1000));
  EXPECT_LT(file.source.reads.size(), 200U);
}

TEST(Wave64, FieldsBeforeADamagedOneAreKept)
{
  const Data good = "INAM" + le32(12) + utf16le("Title") + zeros(2);
  const std::vector<std::pair<std::string, Data>> endings {
    {"a text that is cut off", "IART" + le32(100) + utf16le("Artist")},
    {"a name that is none", zeros(4) + le32(2) + zeros(2)},
    {"a header that is cut off", "IART"},
    {"nothing", {}},
  };
  for(const auto &[what, ending] : endings)
    EXPECT_EQ(TestFile(wave64::file(chunk(summaryGuid(), le32(1000) + good + ending))).summary(), Summary().title("Title")) << what;
  EXPECT_EQ(TestFile(wave64::file(summary({{"INAM", "Title"}, {"IART", "Not counted"}}, 1))).summary(), Summary().title("Title"));
  EXPECT_EQ(TestFile(wave64::file(chunk(summaryGuid(), {}))).summary(), Summary());
}

TEST(Wave64, OtherFormsAreNotRead)
{
  EXPECT_FALSE(TestFile(riffGuid() + le64(40) + guid("avi ")));
  EXPECT_FALSE(TestFile(riffGuid()));
  EXPECT_FALSE(TestFile("riff" + zeros(100)));
}
