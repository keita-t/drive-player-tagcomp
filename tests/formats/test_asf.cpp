// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include <set>
#include <string>

#include "support/formats/asf.h"
#include "support/testfile.h"

using namespace build;
using namespace build::asf;

namespace {

const Data COVER = media(300);

FileProperties playing(std::uint64_t ms, std::uint64_t preroll = 0)
{
  FileProperties properties;
  properties.playMs = ms;
  properties.prerollMs = preroll;
  return properties;
}

}  // namespace

TEST(Asf, TheObjectsOfTheHeaderHaveEveryField)
{
  TestFile file(build::asf::file({
    fileProperties(playing(243500, 3100)),
    streamProperties(),
    contentDescription("Digital Love", "Daft Punk"),
    extendedContentDescription({text("WM/AlbumTitle", "Discovery"), text("WM/AlbumArtist", "Various"), text("WM/Genre", "Electronic"), text("WM/Year", "2001"),
                                dword("WM/TrackNumber", 3), text("WM/PartOfSet", "1/2"), picture(3, COVER, "Front")}),
  }));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Asf);
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").artist("Daft Punk").album("Discovery").albumArtist("Various").genre("Electronic")
                              .year(2001).track(3).disc(1).duration(240400));
  EXPECT_EQ(file.cover(), COVER);
  EXPECT_EQ(file.media->cover()->mimeType, "image/jpeg");
  EXPECT_EQ(file.media->cover()->description, "Front");
}

TEST(Asf, AttributesStandInForAMissingContentDescription)
{
  EXPECT_EQ(TestFile(file({extendedContentDescription({text("Title", "A title"), text("Author", "An author")})})).summary(), Summary().title("A title").artist("An author"));
  EXPECT_EQ(TestFile(file({extendedContentDescription({text("Title", "Behind")}), contentDescription("First", {})})).text("TITLE"), "First");
}

TEST(Asf, AnOlderNumberOfTheTrackCountsFromZero)
{
  EXPECT_EQ(TestFile(file({extendedContentDescription({dword("WM/Track", 4)})})).summary(), Summary().track(5));
  EXPECT_EQ(TestFile(file({extendedContentDescription({dword("WM/Track", 4), text("WM/TrackNumber", "7")})})).summary(), Summary().track(7));
}

TEST(Asf, AnOlderNumberThatIsNoneIsLeftOut)
{
  for(const std::string value : {"", "B2", "1234567890"}) {
    const TestFile file(build::asf::file({extendedContentDescription({text("WM/Track", value), text("Title", "Title")})}));
    EXPECT_EQ(file.text("TRACKNUMBER"), "") << value;
    EXPECT_EQ(file.text("TITLE"), "Title") << value;
  }
}

TEST(Asf, TheYearCanBeInTheDateThatFFmpegWrites)
{
  EXPECT_EQ(TestFile(file({extendedContentDescription({text("date", "2019")})})).summary(), Summary().year(2019));
  EXPECT_EQ(TestFile(file({extendedContentDescription({text("date", "2019"), text("WM/Year", "2020")})})).summary(), Summary().year(2020));
  EXPECT_EQ(TestFile(file({extendedContentDescription({text("date", "2019")}), headerExtension(metadataLibrary({text("WM/Year", "2020")}))})).summary(), Summary().year(2020));
}

TEST(Asf, TheMetadataLibraryHasWhatIsTooLargeForTheRest)
{
  const Data large = media(70000);
  TestFile file(build::asf::file({
    contentDescription("Title", {}),
    extendedContentDescription({text("WM/AlbumTitle", "Of the description")}),
    headerExtension(padding(16) + metadata({text("WM/Genre", "Of the metadata")}) +
                    metadataLibrary({text("WM/AlbumTitle", "Of the library"), text("WM/AlbumArtist", "Of stream 2", 2), text("WM/Year", "1999"), picture(3, large, "Front")})),
  }));
  EXPECT_EQ(file.summary(), Summary().title("Title").album("Of the description").genre("Of the metadata").year(1999));
  EXPECT_EQ(file.cover(), large);
}

TEST(Asf, TheOrderOfTheObjectsDoesNotMatter)
{
  // Windows Media writes the extension first.
  const TestFile file(build::asf::file({
    headerExtension(metadataLibrary({text("WM/Genre", "Second"), text("WM/Genre", "Third")})),
    extendedContentDescription({text("WM/Genre", "First")}),
  }));
  EXPECT_EQ(file.text("GENRE"), "First");
}

TEST(Asf, TheFrontCoverIsPreferred)
{
  TestFile file(build::asf::file({extendedContentDescription({picture(4, "back"), picture(3, "front")})}));
  EXPECT_EQ(file.cover(), "front");
  EXPECT_EQ(file.media->pictures().size(), 2U);
}

TEST(Asf, ABroadcastHasNoLength)
{
  FileProperties live = playing(60000);
  live.broadcast = true;
  EXPECT_EQ(TestFile(file({fileProperties(live), contentDescription("Live", {})})).summary(), Summary().title("Live"));
}

TEST(Asf, TheFileTellsWhenItWasMade)
{
  FileProperties properties = playing(5000, 1000);
  properties.created = (11644473600ULL + 1588748889ULL) * 10000000;
  const TestFile file(build::asf::file({fileProperties(properties)}));
  EXPECT_EQ(file.text("CREATIONTIME"), "2020-05-06T07:08:09Z");
  EXPECT_EQ(file.summary(), Summary().duration(4000));
}

TEST(Asf, StructuresThatAreTooLargeAreAbsent)
{
  tagcomp::Options options;
  options.maxTagSize = 128;
  EXPECT_EQ(TestFile(file({contentDescription(std::string(200, 'x'), {}), extendedContentDescription({text("WM/AlbumTitle", "Album")})}), options).summary(), Summary().album("Album"));
}

TEST(Asf, NamesAreTextAsWell)
{
  tagcomp::Options options;
  options.maxTagSize = 128;
  const Data large = file({headerExtension(metadataLibrary({text(std::string(100, 'x'), "Named at length"), text("WM/AlbumTitle", "Album")}))});
  EXPECT_EQ(TestFile(large).media->tags().size(), 2U);
  EXPECT_EQ(TestFile(large, options).media->tags().size(), 1U);
  EXPECT_EQ(TestFile(large, options).summary(), Summary().album("Album"));
}

TEST(Asf, NeitherTheMediaNorALargeCoverIsReadUnasked)
{
  const Data large = media(150000);
  TestFile file(build::asf::file({fileProperties(playing(10000)), contentDescription("Title", "Artist"), headerExtension(metadataLibrary({picture(3, large)}))}, 400000));
  EXPECT_EQ(file.summary(), Summary().title("Title").artist("Artist").duration(10000));
  EXPECT_EQ(file.source.reads.size(), 1U);
  EXPECT_EQ(file.cover(), large);
  EXPECT_EQ(file.source.reads.size(), 2U);
  EXPECT_FALSE(file.source.hasRead(file.data.size() - 1));
}

TEST(Asf, PaddingEndsTheWalks)
{
  std::vector<Data> objects(2000, padding(0));
  objects.push_back(contentDescription("Too far", {}));
  const TestFile byObjects(file(objects), exactReads());
  EXPECT_EQ(byObjects.summary(), Summary());
  EXPECT_LT(byObjects.source.reads.size(), 200U);

  std::vector<Attribute> attributes(2000, text("X/Padding", ""));
  attributes.push_back(text("WM/AlbumTitle", "Too far"));
  const TestFile byAttributes(file({contentDescription("Title", {}), headerExtension(metadataLibrary(attributes))}), exactReads());
  EXPECT_EQ(byAttributes.summary(), Summary().title("Title"));
  EXPECT_LT(byAttributes.source.reads.size(), 1000U);
}

TEST(Asf, AFileThatEndsInItsHeaderIsNotRead)
{
  EXPECT_FALSE(TestFile(file({}).substr(0, 20)));
  Data tooSmall = file({});
  tooSmall[16] = 29;
  EXPECT_FALSE(TestFile(tooSmall)) << "a header that has no room for its own fields";
}

TEST(Asf, WhatIsWholeBeforeTheEndOfACutOffFileIsKept)
{
  const Data description = contentDescription("Title", "Artist");
  const Data whole = file({description, headerExtension(metadata({text("WM/AlbumTitle", "Album"), text("WM/Genre", "Genre")}))}, 0);
  std::set<std::string> found;
  for(std::size_t size = 30 + description.size(); size <= whole.size(); ++size) {
    const TestFile cut(whole.substr(0, size));
    EXPECT_EQ(cut.text("TITLE"), "Title") << size;
    found.insert(cut.text("ALBUM") + '/' + cut.text("GENRE"));
  }
  EXPECT_EQ(found, (std::set<std::string> {"/", "Album/", "Album/Genre"})) << "a value is read whole or not at all";
}

TEST(Asf, AValueThatIsLargerThanItsObjectIsNotRead)
{
  Data attributes = metadata({text("WM/AlbumTitle", "Album")});
  attributes[24 + 2 + 8] = 100;  // The size of the value, behind the header of the object, the count and the first fields of the attribute.
  EXPECT_EQ(TestFile(file({contentDescription("Title", "Artist"), headerExtension(attributes)})).summary(), Summary().title("Title").artist("Artist"));
}

TEST(Asf, APictureWithoutAWholeImageIsLeftOut)
{
  asf::Attribute larger = picture(3, COVER);
  larger.value[2] = 0x7F;  // The size of the image.
  TestFile file(build::asf::file({extendedContentDescription({picture(3, {}), larger, picture(4, "back"), text("Title", "Title")})}));
  EXPECT_EQ(file.media->pictures().size(), 1U);
  EXPECT_EQ(file.cover(), "back");
  EXPECT_EQ(file.text("TITLE"), "Title");
}
