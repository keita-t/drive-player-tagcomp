// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/tak.h"
#include "support/tagforms/apev2.h"
#include "support/testfile.h"

using namespace build;

TEST(Tak, TheHeaderTimesTheFileAndTheTagIsAtItsEnd)
{
  const Data tag = apev2::tag(apev2::item("Title", "Digital Love") + apev2::item("Artist", "Daft Punk"));
  const TestFile file(tak::file(tak::streamInformation(44100ULL * 301, 44100) + tak::block(4, media(4)), tag, 1000000));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Tak);
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").artist("Daft Punk").duration(301000));
  EXPECT_EQ(file.source.reads.size(), 2U) << "the start and the end";
  EXPECT_FALSE(file.source.hasRead(file.data.size() / 2));
}

TEST(Tak, NumbersOfAnySizeAreRead)
{
  EXPECT_EQ(TestFile(tak::file(tak::streamInformation(0x7FFFFFFFF, 192000))).summary(), Summary().duration(178956971));
  EXPECT_EQ(TestFile(tak::file(tak::streamInformation(6000, 6000))).summary(), Summary().duration(1000));
  EXPECT_EQ(TestFile(tak::file(tak::streamInformation(0, 44100))).summary(), Summary());
}

TEST(Tak, OtherBlocksAreSkippedButNotForever)
{
  const Data information = tak::streamInformation(44100, 44100);
  EXPECT_EQ(TestFile(tak::file(tak::block(5, zeros(100)) + tak::block(0x82, media(20)) + information)).summary(), Summary().duration(1000));
  EXPECT_EQ(TestFile(tak::file(tak::block(0, {}) + information)).summary(), Summary()) << "nothing follows the last block";
  EXPECT_EQ(TestFile(tak::file(tak::block(1, media(8)) + information)).summary(), Summary()) << "too short";
  Data padding;
  for(int i = 0; i < 1000; ++i)
    padding += tak::block(5, {});
  const TestFile file(tak::file(padding + information), exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 100U);
}

TEST(Tak, AMagicAloneIsAFile)
{
  const TestFile file("tBaK");
  EXPECT_TRUE(file);
  EXPECT_EQ(file.summary(), Summary());
}
