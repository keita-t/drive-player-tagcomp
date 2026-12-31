// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/caf.h"
#include "support/testfile.h"

using namespace build;

TEST(Caf, ApplesNamesAreUnderstoodAndThePacketTableTimesTheFile)
{
  const TestFile file(caf::file(caf::description(44100) +
                                caf::info({{"title", "Digital Love"}, {"artist", "Daft Punk"}, {"album", "Discovery"}, {"genre", "House"}, {"year", "2001"}, {"track number", "3/14"},
                                           {"composer", "Somebody"}, {"comments", "A comment"}}) +
                                caf::audio(300000) + caf::packetTable(44100ULL * 301)));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Caf);
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").artist("Daft Punk").album("Discovery").genre("House").year(2001).track(3).duration(301000));
  EXPECT_EQ(file.text("COMPOSER"), "Somebody");
  EXPECT_EQ(file.text("COMMENT"), "A comment");
  EXPECT_EQ(file.source.reads.size(), 2U) << "the start and the packet table behind the audio";
  EXPECT_FALSE(file.source.hasRead(file.data.size() / 2));
}

TEST(Caf, FFmpegsNamesAreUnderstoodAndAConstantRateTimesTheFile)
{
  const TestFile file(caf::file(caf::description(16000, 2, 1) + caf::info({{"Title", "Clip"}, {"album_artist", "Various"}, {"date", "2019-08-01"}, {"track", "2/9"}, {"disc", "1/2"}}) +
                                caf::audio(32000)));
  EXPECT_EQ(file.summary(), Summary().title("Clip").albumArtist("Various").year(2019).track(2).disc(1).duration(1000));
}

TEST(Caf, ARecordingThatWasNotFinishedPlaysToTheEnd)
{
  EXPECT_EQ(TestFile(caf::file(caf::description(8000, 1, 1) + caf::audio(16000, true))).summary(), Summary().duration(2000));
}

TEST(Caf, PaddingEndsTheWalk)
{
  Data padding;
  for(int i = 0; i < 1000; ++i)
    padding += caf::chunk("free", {});
  const TestFile file(caf::file(padding + caf::info({{"title", "Too far"}})), exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 200U);
}
