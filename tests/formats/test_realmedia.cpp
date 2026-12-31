// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/realmedia.h"
#include "support/testfile.h"

using namespace build;

TEST(RealMedia, TheDescriptionAndThePropertiesAreRead)
{
  const TestFile file(realmedia::file(realmedia::properties(301000) + realmedia::content({"Clip", "Camera", "(c) 2004", "Holiday"}) + realmedia::chunk("MDPR", media(100)), 200000));
  EXPECT_EQ(file.media->format(), tagcomp::Format::RealMedia);
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").duration(301000));
  EXPECT_EQ(file.text("COPYRIGHT"), "(c) 2004");
  EXPECT_EQ(file.text("COMMENT"), "Holiday");
  EXPECT_EQ(file.source.reads.size(), 1U);
}

TEST(RealMedia, TextIsUtf8OrLatin1)
{
  EXPECT_EQ(TestFile(realmedia::file(realmedia::content({"Caf\xE9", "Gar\xE7on"}))).summary(), Summary().title("Caf\u00E9").artist("Gar\u00E7on"));
  EXPECT_EQ(TestFile(realmedia::file(realmedia::content({"Caf\u00E9", ""}))).summary(), Summary().title("Caf\u00E9"));
}

TEST(RealMedia, PaddingEndsTheWalk)
{
  Data padding;
  for(int i = 0; i < 1000; ++i)
    padding += realmedia::chunk("PAD!", {});
  const TestFile file(realmedia::file(padding + realmedia::content({"Too far"})), exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 200U);
}

TEST(RealMedia, TheOlderFormatOfRealAudioIsNotRead)
{
  EXPECT_FALSE(TestFile(".ra\xFD" + media(500)));
}
