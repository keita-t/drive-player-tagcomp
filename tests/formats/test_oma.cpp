// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/oma.h"
#include "support/tagforms/id3.h"
#include "support/testfile.h"

using namespace build;

namespace {

const Data COVER = media(2000);

}  // namespace

TEST(Oma, TheTagHasAMagicOfItsOwnAndAtrac3IsTimedByItsFrames)
{
  id3::TagOptions options;
  options.magic = "ea3";
  const auto field = [](const std::string &id, const std::string &value) { return id3::text(3, id, value, id3::Utf16); };
  const Data tag = id3::tag(3, field("TIT2", "Clip") + field("TPE1", "Artist") + field("TALB", "Album") + field("TCON", "Pop") + field("TYER", "2004") + field("TRCK", "3") +
                                 id3::picture(3, 3, COVER), options);
  // 431 frames of 1024 samples at 44.1 kHz.
  TestFile file(tag + oma::header(oma::Atrac3, oma::parameters(384)) + media(431 * 384));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Oma);
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Artist").album("Album").genre("Pop").year(2004).track(3).duration(10008));
  EXPECT_EQ(file.cover(), COVER);
  EXPECT_EQ(file.source.reads.size(), 1U);
}

TEST(Oma, TheOtherCodecsHaveFramesOfTheirOwn)
{
  EXPECT_EQ(TestFile(oma::header(oma::Atrac3Plus, 1U << 13 | 0x5F) + media(100 * (0x5F * 8 + 8))).summary(), Summary().duration(4644));
  EXPECT_EQ(TestFile(oma::header(oma::Lpcm, 0) + media(44100 * 4)).summary(), Summary().duration(1000));
  const TestFile unknown(oma::header(oma::Mp3, 0) + media(1000));
  EXPECT_TRUE(unknown);
  EXPECT_EQ(unknown.summary(), Summary());
}

TEST(Oma, ATagWithoutTheHeaderIsEnough)
{
  id3::TagOptions options;
  options.magic = "ea3";
  EXPECT_EQ(TestFile(id3::tag(3, id3::text(3, "TIT2", "Title"), options)).summary(), Summary().title("Title"));
}
