// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/deflate.h"
#include "support/formats/gym.h"
#include "support/testfile.h"

using namespace build;

TEST(Gym, TheHeaderHasTextsAndTheLogTheLength)
{
  const TestFile file(gym::file({"Green Hill", "A Game", "1991 Somebody", "An Emulator", "Another", "A comment"}, gym::pictures(180)));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Gym);
  EXPECT_EQ(file.summary(), Summary().title("Green Hill").album("A Game").duration(3000));
  EXPECT_EQ(file.text("COPYRIGHT"), "1991 Somebody");
  EXPECT_EQ(file.text("ENCODING"), "An Emulator");
  EXPECT_EQ(file.text("ENCODEDBY"), "Another");
  EXPECT_EQ(file.text("COMMENT"), "A comment");
  EXPECT_EQ(file.media->tags()[0].form, tagcomp::TagForm::GymHeader);
  EXPECT_EQ(file.media->tags()[0].nativeName, "Song");
  EXPECT_EQ(file.source.reads.size(), 1U);
}

TEST(Gym, WhatFillsATextUpIsNoText)
{
  EXPECT_TRUE(TestFile(gym::file({"Unknown Song", "Unknown Game", "Unknown Publisher", "", "Unknown Person", "Header added by YMAMP"}, {})).media->tags().empty());
  const std::string longest(32, 'x');
  EXPECT_EQ(TestFile(gym::file({longest, "Game" + std::string(28, ' ')}, {})).summary(), Summary().title(longest).album("Game"));
  EXPECT_EQ(TestFile(gym::file({"Caf\xE9", "Caf\u00E9"}, {})).summary(), Summary().title("Caf\u00E9").album("Caf\u00E9"));
}

TEST(Gym, ValuesThatAreZeroAreNoPictures)
{
  EXPECT_EQ(TestFile(gym::file({}, bytes({1, 0, 0, 2, 0, 0, 3, 0, 0, 0, 0}))).summary(), Summary().duration(50));
  EXPECT_EQ(TestFile(gym::file({}, bytes({0, 0, 0, 1, 0}))).summary(), Summary().duration(50)) << "a command that is cut off";
  EXPECT_EQ(TestFile(gym::file({}, {})).summary(), Summary());
}

TEST(Gym, TheLogCanBeCompressed)
{
  const Data log = gym::pictures(18000);
  const auto size = static_cast<std::uint32_t>(log.size());
  EXPECT_EQ(TestFile(gym::file({"Song"}, deflate::zlib(deflate::stored(log)), size)).summary(), Summary().title("Song").duration(300000));
  EXPECT_EQ(TestFile(gym::file({"Song"}, deflate::zlib(deflate::Writer().fixed(deflate::literals(log), true).data()), size)).summary(), Summary().title("Song").duration(300000));
}

TEST(Gym, ACompressedLogThatIsNotWholeLeavesTheLengthOpen)
{
  const Data log = gym::pictures(90);
  const auto size = static_cast<std::uint32_t>(log.size());
  const Data compressed = deflate::zlib(deflate::stored(log));
  EXPECT_EQ(TestFile(gym::file({"Song"}, compressed.substr(0, 100), size)).summary(), Summary().title("Song"));
  EXPECT_EQ(TestFile(gym::file({"Song"}, compressed, size + 1)).summary(), Summary().title("Song"));
  EXPECT_EQ(TestFile(gym::file({"Song"}, compressed, 0xFFFFFFFF)).summary(), Summary().title("Song"));
  for(const Data &start : {Data(), byte(0x78), bytes({0x79, 0x9C}), bytes({0x78, 0x9D}), bytes({0x78, 0xBB})})
    EXPECT_EQ(TestFile(gym::file({"Song"}, start + compressed.substr(std::min<std::size_t>(start.size(), 2)).substr(0, start.size() < 2 ? 0 : Data::npos), size)).summary(),
              Summary().title("Song")) << "no zlib, or with a dictionary";
}

TEST(Gym, ALogTheSourceDoesNotGiveLeavesTheLengthOpen)
{
  tagcomp::Options options;
  options.readSize = 428;
  const TestFile file(gym::file({"Song"}, gym::pictures(90)), options, 1);
  EXPECT_EQ(file.summary(), Summary().title("Song"));
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Gym, AFileWithoutAWholeHeaderIsNone)
{
  EXPECT_FALSE(TestFile("GYMX" + zeros(400)));
  EXPECT_FALSE(TestFile(gym::pictures(90))) << "it had no header at first";
}
