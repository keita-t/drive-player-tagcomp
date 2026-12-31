// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/vqf.h"
#include "support/testfile.h"

using namespace build;
using vqf::chunk;

TEST(Vqf, TheChunksInFrontOfTheAudioAreRead)
{
  const TestFile file(vqf::file(vqf::format(80) + chunk("NAME", "Clip") + chunk("COMT", "A comment") + chunk("AUTH", "Camera") + chunk("(c) ", "(c) 1999") + chunk("FILE", "clip.vqf") +
                                  chunk("ALBM", "Holiday") + chunk("GENR", "Pop") + chunk("YEAR", "1999") + chunk("TRCK", "3") + chunk("MUSC", "Somebody") + vqf::size(3010000),
                                3010000));
  EXPECT_EQ(file.media->format(), tagcomp::Format::TwinVq);
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").genre("Pop").year(1999).track(3).duration(301000));
  EXPECT_EQ(file.text("COMMENT"), "A comment");
  EXPECT_EQ(file.text("COPYRIGHT"), "(c) 1999");
  EXPECT_EQ(file.text("COMPOSER"), "Somebody");
  const auto &tags = file.media->tags();
  EXPECT_TRUE(std::any_of(tags.begin(), tags.end(), [](const auto &tag) { return tag.nativeName == "FILE" && tag.name.empty() && tag.value == "clip.vqf"; }));
  EXPECT_EQ(file.source.reads.size(), 1U);
}

TEST(Vqf, AYearAndATrackCanBeNumbers)
{
  EXPECT_EQ(TestFile(vqf::file(chunk("YEAR", be16(1999)) + chunk("TRCK", be16(7)))).summary(), Summary().year(1999).track(7));
  EXPECT_EQ(TestFile(vqf::file(chunk("YEAR", be16(1999) + byte(12)) + chunk("TRAC", be16(300)))).summary(), Summary().year(1999).track(300)) << "with a month";
  EXPECT_EQ(TestFile(vqf::file(chunk("YEAR", be16(0)) + chunk("TRCK", "12"))).summary(), Summary().track(12));
  EXPECT_EQ(TestFile(vqf::file(chunk("YEAR", "1999-12-31") + chunk("TRCK", "7/12"))).summary(), Summary().year(1999).track(7));
}

TEST(Vqf, TextIsUtf8OrLatin1)
{
  EXPECT_EQ(TestFile(vqf::file(chunk("NAME", "Caf\xE9") + chunk("AUTH", "Caf\u00E9"))).summary(), Summary().title("Caf\u00E9").artist("Caf\u00E9"));
}

TEST(Vqf, TheAudioThatIsThereTimesTheFile)
{
  EXPECT_EQ(TestFile(vqf::file(vqf::format(80), 10000)).summary(), Summary().duration(1000)) << "without a size";
  EXPECT_EQ(TestFile(vqf::file(vqf::format(80) + vqf::size(20000), 10000)).summary(), Summary().duration(1000)) << "cut off";
  EXPECT_EQ(TestFile(vqf::file(vqf::format(80) + vqf::size(5000), 10000)).summary(), Summary().duration(500));
  EXPECT_EQ(TestFile(vqf::file(vqf::format(0))).summary(), Summary());
  EXPECT_EQ(TestFile(vqf::file(chunk("COMM", be32(0)))).summary(), Summary());
  EXPECT_EQ(TestFile("TWIN97012000" + be32(100) + vqf::format(80)).summary(), Summary()) << "no audio at all";
}

TEST(Vqf, ChunksForOtherProgramsAreSkippedButNotForever)
{
  const TestFile known(vqf::file(chunk("ENCD", media(10)) + chunk("_ID3", media(100)) + chunk("EXTR", {}) + chunk("NAME", "Title")));
  EXPECT_EQ(known.media->tags().size(), 1U);
  EXPECT_EQ(known.summary(), Summary().title("Title"));
  Data padding;
  for(int i = 0; i < 1000; ++i)
    padding += chunk("EXTR", {});
  const TestFile file(vqf::file(padding + chunk("NAME", "Too far")), exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 200U);
}

TEST(Vqf, AChunkThatIsCutOffEndsTheFile)
{
  const Data whole = vqf::file(chunk("NAME", "Title") + chunk("AUTH", "Artist"), 0);
  EXPECT_EQ(TestFile(whole.substr(0, whole.size() - 6)).summary(), Summary().title("Title"));
}

TEST(Vqf, TheMagicIsAWordAndNeedsAVersion)
{
  EXPECT_FALSE(TestFile("TWINS were born today, and both are doing well."));
  EXPECT_FALSE(TestFile("TWIN9701"));
  EXPECT_TRUE(TestFile("TWIN00052200" + be32(0) + "DATA"));
}
