// SPDX-License-Identifier: Apache-2.0
//
// APE tags, in the TAK files that have them.
#include <gtest/gtest.h>

#include "support/formats/tak.h"
#include "support/tagforms/apev2.h"
#include "support/testfile.h"

using namespace build;
using apev2::item;

namespace {

const Data COVER = media(300);

/// A file whose length nobody states, with \p tag at its end.
Data tagged(const Data &tag) { return tak::file({}, tag); }

}  // namespace

TEST(Apev2, TheUsualKeysHaveNames)
{
  const TestFile file(tagged(apev2::tag(item("Title", "Clip") + item("Artist", "Camera") + item("Album", "Holiday") + item("Album Artist", "Family") + item("Genre", "Folk") +
                                        item("Year", "2019-08-01") + item("Track", "3/12") + item("Disc", "1/2") + item("Composer", "Somebody") + item("MixArtist", "Another") +
                                        item("REPLAYGAIN_TRACK_GAIN", "-7.0 dB"))));
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").albumArtist("Family").genre("Folk").year(2019).track(3).disc(1));
  EXPECT_EQ(file.text("COMPOSER"), "Somebody");
  EXPECT_EQ(file.text("REMIXER"), "Another");
  EXPECT_EQ(file.text("REPLAYGAIN_TRACK_GAIN"), "-7.0 dB");
  EXPECT_EQ(file.media->tags()[0].form, tagcomp::TagForm::Apev2);
  EXPECT_EQ(file.media->tags().find("REMIXER")->nativeName, "MixArtist");
}

TEST(Apev2, AnItemCanHaveSeveralValues)
{
  const TestFile file(tagged(apev2::tag(item("Artist", Data("One\0Two\0\0Three\0", 15)) + item("Title", "Title"))));
  EXPECT_EQ(file.media->tags().values("ARTIST"), (std::vector<std::string> {"One", "Two", "Three"}));
  EXPECT_EQ(file.text("TITLE"), "Title");
}

TEST(Apev2, TextIsUtf8AndWasNotAlways)
{
  EXPECT_EQ(TestFile(tagged(apev2::tag(item("Title", "\u5922")))).text("TITLE"), "\u5922");
  apev2::TagOptions first;
  first.version = 1000;
  first.hasHeader = false;
  EXPECT_EQ(TestFile(tagged(apev2::tag(item("Title", "Caf\xE9"), first))).text("TITLE"), "Caf\u00E9");
  EXPECT_EQ(TestFile(tagged(apev2::tag(item("Title", "Caf\u00E9"), first))).text("TITLE"), "Caf\u00E9");
}

TEST(Apev2, PicturesAreFoundByTheirKeysAndTypedByTheirFiles)
{
  TestFile file(tagged(apev2::tag(apev2::picture("Cover Art (Back)", "back.png", "back") + apev2::picture("COVER ART (FRONT)", "Cover Art (Front).JPG", COVER) +
                                  apev2::picture("Cover Art (Publisher Logotype)", "logo", "logo") + apev2::picture("Cover Art (Something)", "a.xyz", "other") +
                                  item("Title", "Title"))));
  EXPECT_EQ(file.summary(), Summary().title("Title"));
  const auto pictures = file.media->pictures();
  ASSERT_EQ(pictures.size(), 4U);
  EXPECT_EQ(pictures[0].type, tagcomp::PictureType::BackCover);
  EXPECT_EQ(pictures[0].mimeType, "image/png");
  EXPECT_EQ(file.image(pictures[0]), "back");
  EXPECT_EQ(pictures[1].type, tagcomp::PictureType::FrontCover);
  EXPECT_EQ(pictures[1].mimeType, "image/jpeg");
  EXPECT_EQ(pictures[1].fileName, "Cover Art (Front).JPG");
  EXPECT_EQ(pictures[2].type, tagcomp::PictureType::PublisherLogo);
  EXPECT_EQ(pictures[2].mimeType, "");
  EXPECT_EQ(pictures[3].type, tagcomp::PictureType::Other);
  EXPECT_EQ(pictures[3].mimeType, "") << "not the end of a file name for an image";
  EXPECT_EQ(file.cover(), COVER);
}

TEST(Apev2, ALargeCoverIsOnlyReadWhenItIsAskedFor)
{
  const Data large = media(500000);
  TestFile file(tagged(apev2::tag(item("Title", "Before") + apev2::picture("Cover Art (Front)", "a.jpg", large) + item("Album", "Behind"))));
  EXPECT_EQ(file.summary(), Summary().title("Before").album("Behind"));
  EXPECT_LT(file.source.bytesRead(), 200000U);
  EXPECT_EQ(file.media->cover()->size, large.size());
  EXPECT_EQ(file.cover(), large);
}

TEST(Apev2, PicturesWithoutAnImageAreNone)
{
  TestFile file(tagged(apev2::tag(apev2::picture("Cover Art (Front)", "a.jpg", {}) + item("Cover Art (Front)", "no zero", apev2::Binary) + item("Cover Art (Front)", {}, apev2::Binary) +
                                  item("Cover Art (Front)", "a.jpg", apev2::Link) + item("Title", "Title"))));
  EXPECT_TRUE(file.media->pictures().empty());
  EXPECT_EQ(file.text("TITLE"), "Title");
}

TEST(Apev2, OtherBinaryItemsAreLeftOutAndLinksAreText)
{
  const TestFile file(tagged(apev2::tag(item("Something", "binary", apev2::Binary) + item("Related", "https://example.org", apev2::Link))));
  ASSERT_EQ(file.media->tags().size(), 1U);
  EXPECT_EQ(file.text("RELATED"), "https://example.org");
}

TEST(Apev2, AnId3v1TagCanFollow)
{
  const Data id3v1 = "TAG" + Data("Old title") + zeros(116);
  ASSERT_EQ(id3v1.size(), 128U);
  EXPECT_EQ(TestFile(tagged(apev2::tag(item("Title", "Title")) + id3v1)).summary(), Summary().title("Title"));
  EXPECT_EQ(TestFile(tagged(id3v1)).summary(), Summary());
}

TEST(Apev2, ATagThatIsLargerThanOneReadIsReadWhole)
{
  Data items;
  for(int i = 0; i < 300; ++i)
    items += item("Key " + std::to_string(i), std::string(50, 'x'));
  const TestFile file(tagged(apev2::tag(item("Title", "First") + items + item("Album", "Last"))));
  EXPECT_EQ(file.summary(), Summary().title("First").album("Last"));
  EXPECT_EQ(file.media->tags().size(), 302U);
}

TEST(Apev2, ItemsBeforeADamagedOneAreKept)
{
  const std::vector<std::pair<std::string, Data>> endings {
    {"a value that is cut off", le32(100) + le32(0) + "Artist" + zeros(1) + "Some"},
    {"a key without an end", le32(1) + le32(0) + "Artist"},
    {"a key that is too long", item(std::string(256, 'k'), "x") + item("Artist", "Behind")},
    {"a key that is none", item("Art\xEFst", "x") + item("Artist", "Behind")},
    {"an empty key", item("", "x") + item("Artist", "Behind")},
    {"less than a header", zeros(5)},
  };
  for(const auto &[what, ending] : endings)
    EXPECT_EQ(TestFile(tagged(apev2::tag(item("Title", "Title") + ending))).summary(), Summary().title("Title")) << what;
}

TEST(Apev2, OnlyAsManyItemsAreReadAsAreStatedAndSensible)
{
  apev2::TagOptions options;
  options.count = 1;
  EXPECT_EQ(TestFile(tagged(apev2::tag(item("Title", "Title") + item("Artist", "Artist"), options))).summary(), Summary().title("Title"));
  options.count = 0xFFFFFFFF;
  Data items;
  for(int i = 0; i < 6000; ++i)
    items += item("Key", "x");
  EXPECT_EQ(TestFile(tagged(apev2::tag(items, options))).media->tags().size(), 4096U);
}

TEST(Apev2, ItemsAreKeptWhenTheSourceGivesUp)
{
  // More than what is read of the end of the file at once.
  Data items = item("Title", "Title");
  for(int i = 0; i < 100; ++i)
    items += item("Key", std::string(100, 'x'));
  const Data data = tagged(apev2::tag(items + apev2::picture("Cover Art (Front)", "a.jpg", media(5000)) + item("Album", "Last")));
  const std::size_t reads = TestFile(data, exactReads()).source.reads.size();
  bool hadTitleOnly = false;
  for(std::size_t i = 0; i < reads; ++i) {
    const TestFile file(data, exactReads(), i);
    EXPECT_LE(file.source.refused, 1U);
    if(!file)
      continue;
    EXPECT_FALSE(file.media->isComplete());
    for(const tagcomp::Tag &tag : file.media->tags())
      EXPECT_TRUE(tag.value == "Title" || tag.value == "Last" || tag.value == std::string(100, 'x')) << tag.value;
    hadTitleOnly = hadTitleOnly || file.summary() == Summary().title("Title");
  }
  EXPECT_TRUE(hadTitleOnly);
}

TEST(Apev2, OtherEndsAreNoTag)
{
  const Data tag = apev2::tag(item("Title", "Title"));
  EXPECT_EQ(TestFile(tagged(tag + "x")).summary(), Summary()) << "something behind it";
  EXPECT_EQ(TestFile(tagged(tag.substr(0, 32))).summary(), Summary()) << "a header by itself";
  const auto footer = [](std::uint32_t size) { return "APETAGEX" + le32(2000) + le32(size) + le32(1) + zeros(12); };
  EXPECT_EQ(TestFile(tagged(item("Title", "Title") + footer(10))).summary(), Summary()) << "smaller than it is itself";
  EXPECT_EQ(TestFile(tagged(item("Title", "Title") + footer(1000000))).summary(), Summary()) << "larger than the file";
}

TEST(Apev2, TextThatIsTooLargeIsAbsent)
{
  tagcomp::Options options;
  options.maxTagSize = 100;
  EXPECT_EQ(TestFile(tagged(apev2::tag(item("Comment", std::string(200, 'x')) + item("Title", "Title"))), options).summary(), Summary().title("Title"));
}
