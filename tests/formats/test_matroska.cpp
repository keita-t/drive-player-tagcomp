// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/matroska.h"
#include "support/testfile.h"

using namespace build;
using namespace build::matroska;

namespace {

constexpr std::uint32_t TAGS = 0x1254C367;

/// The elements before one small cluster.
Data plain(const std::vector<Data> &elements, const FileOptions &options = {})
{
  std::vector<Child> children(elements.begin(), elements.end());
  children.emplace_back(cluster(64));
  return file(children, options);
}

Data titled(const std::string &title, std::optional<double> duration = {})
{
  InfoOptions options;
  options.title = title;
  options.duration = duration;
  return info(options);
}

Data lasting(double duration, std::optional<std::uint64_t> scale = {})
{
  InfoOptions options;
  options.duration = duration;
  options.timestampScale = scale;
  return info(options);
}

const Data COVER = media(2000);

const Data INFO = titled("Digital Love", 301000.0);
const Data TAGS_OF_ALBUM_AND_TRACK =
  tags(tag({{"TITLE", "Discovery"}, {"ARTIST", "Daft Punk"}}, {50, {}}) + tag({{"ARTIST", "Daft Punk"}}, {30, {}}));
const Data ATTACHMENTS = attachments(attachedFile("cover.jpg", "image/jpeg", COVER));

Summary tagged()
{
  return Summary().title("Digital Love").artist("Daft Punk").album("Discovery").albumArtist("Daft Punk").duration(301000);
}

}  // namespace

TEST(Matroska, TagsOfAlbumAndTrackHaveTheirOwnNames)
{
  const TestFile file(plain({
    titled("Segment title", 225000.0),
    tags(tag({{"TITLE", "Discovery"}, {"ARTIST", "Daft Punk"}, {"PART_NUMBER", "2/3"}, {"DATE_RELEASED", "2001-03-12"}, {"GENRE", "Electronic"}}, {50, {}}) +
         tag({{"TITLE", "Digital Love"}, {"ARTIST", "Daft Punk feat. DJ"}, {"PART_NUMBER", "03/14"}}, {30, {}})),
  }));
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").artist("Daft Punk feat. DJ").album("Discovery").albumArtist("Daft Punk").genre("Electronic")
                              .year(2001).track(3).disc(2).duration(225000));
}

TEST(Matroska, TagsWithoutALevelDescribeTheTrack)
{
  // As FFmpeg writes them, with names of its own for the album. It also has tags for single streams, which name these.
  const TestFile file(plain({
    titled("Song Title", 3008.0),
    tags(tag({{"ARTIST", "Track Artist"}, {"ALBUM", "The Album"}, {"ALBUM_ARTIST", "Album Artist"}, {"GENRE", "Rock"}, {"DATE", "2001-03-12"},
              {"PART_NUMBER", "4/14"}, {"DISC", "1/2"}}) +
         tag({{"TITLE", "Stream name"}, {"ARTIST", "Encoder"}}, {{}, 77})),
  }));
  EXPECT_EQ(file.summary(), Summary().title("Song Title").artist("Track Artist").album("The Album").albumArtist("Album Artist").genre("Rock")
                              .year(2001).track(4).disc(1).duration(3008));
}

TEST(Matroska, TheTitleOfATagIsPreferredToThatOfTheSegment)
{
  const TestFile file(plain({titled("Segment title"), tags(tag({{"TITLE", "Track title"}}, {30, {}}))}));
  EXPECT_EQ(file.text("TITLE"), "Track title");
  EXPECT_EQ(file.media->tags().values("TITLE"), std::vector<std::string> {"Track title"});
}

TEST(Matroska, TagsOfAPartAreNotThoseOfTheFile)
{
  const TestFile file(plain({tags(tag({{"TITLE", "Edition"}, {"ARTIST", "Label"}}, {60, {}}) + tag({{"TITLE", "One stream"}}, {30, 5}) +
                                  tag({{"ARTIST", "Everyone"}}, {30, 0}))}));
  EXPECT_EQ(file.summary(), Summary().artist("Everyone"));
  // The level of an edition has no common name, but the tag is there to see.
  const auto &all = file.media->tags();
  EXPECT_TRUE(std::any_of(all.begin(), all.end(), [](const auto &tag) { return tag.nativeName == "60/TITLE" && tag.name.empty(); }));
}

TEST(Matroska, ATagCanBeOfAnyPartOfTheFile)
{
  const Data title = element(0x67C8, element(0x45A3, "TITLE") + element(0x4487, "Of the part"));
  // The IDs of a track, an edition, a chapter and an attachment.
  for(const std::uint32_t part : {0x63C5, 0x63C9, 0x63C4, 0x63C6}) {
    const auto titleFor = [&](unsigned uid) { return TestFile(plain({tags(element(0x7373, element(0x63C0, number(part, uid)) + title))})).text("TITLE"); };
    EXPECT_EQ(titleFor(5), "") << std::hex << part;
    EXPECT_EQ(titleFor(0), "Of the part") << "zero stands for all of them";
  }
}

TEST(Matroska, ATagCanStateItsLanguage)
{
  const auto languageOf = [](const Data &languages) {
    const TestFile file(plain({tags(element(0x7373, element(0x67C8, element(0x45A3, "TITLE") + languages + element(0x4487, "Title"))))}));
    const tagcomp::Tag *title = file.media->tags().find("TITLE");
    return title ? title->language : "no title";
  };
  EXPECT_EQ(languageOf({}), "");
  EXPECT_EQ(languageOf(element(0x447A, "jpn")), "jpn");
  EXPECT_EQ(languageOf(element(0x447A, "und")), "") << "undetermined";
  EXPECT_EQ(languageOf(element(0x447A, "jpn") + element(0x447B, "ja-JP")), "ja-JP") << "the newer element is preferred";
}

TEST(Matroska, TheFirstOfSeveralTagsElementsCounts)
{
  const TestFile file(plain({tags(tag({{"ARTIST", "First"}}, {30, {}})), tags(tag({{"ARTIST", "Second"}, {"GENRE", "Later"}}, {30, {}}))}));
  EXPECT_EQ(file.text("ARTIST"), "First");
  EXPECT_EQ(file.text("GENRE"), "Later");
}

TEST(Matroska, TheReleaseIsTheYearOfAFile)
{
  EXPECT_EQ(TestFile(plain({tags(tag({{"DATE_RECORDED", "1999"}, {"DATE_RELEASED", "2001"}}))})).media->tags().year(), 2001);
  EXPECT_EQ(TestFile(plain({tags(tag({{"DATE", "1998"}, {"DATE_RECORDED", "1999"}}))})).media->tags().year(), 1999);
  EXPECT_EQ(TestFile(plain({tags(tag({{"DATE_RELEASED", "unknown"}, {"DATE", "1998"}}))})).media->tags().year(), 1998);
}

TEST(Matroska, TheDurationIsScaled)
{
  EXPECT_EQ(TestFile(plain({lasting(30000.0, 100000)})).summary(), Summary().duration(3000));
}

TEST(Matroska, TheDurationCanHaveHalfTheSize)
{
  InfoOptions options;
  options.more = element(0x4489, be32(bitsOf(12345.0F)));
  EXPECT_EQ(TestFile(plain({info(options)})).summary(), Summary().duration(12345));
}

TEST(Matroska, NamesOfTheSpecificationAreUnderstood)
{
  Target album;
  album.level = 50;
  const TestFile file(plain({tags(tag({{"TOTAL_PARTS", "2"}, {"CATALOG_NUMBER", "ABC-1"}, {"LABEL", "Records"}}, album) +
                                  tag({{"PART_NUMBER", "3"}, {"TOTAL_PARTS", "12"}, {"INITIAL_KEY", "Am"}, {"ENCODER_SETTINGS", "best"}, {"ENCODER", "Muxer"}}))}));
  for(const auto &[name, value] : Values {{"DISCTOTAL", "2"}, {"CATALOGNUMBER", "ABC-1"}, {"LABEL", "Records"}, {"TRACKNUMBER", "3"}, {"TRACKTOTAL", "12"}, {"INITIALKEY", "Am"},
                                          {"ENCODING", "best"}, {"ENCODEDBY", "Muxer"}})
    EXPECT_EQ(file.text(name), value) << name;
}

TEST(Matroska, PaddingCanComeBeforeTheSegment)
{
  EXPECT_EQ(TestFile(ebmlHeader() + padding(300) + element(0x18538067, tags(tag({{"TITLE", "Title"}})))).text("TITLE"), "Title");
}

TEST(Matroska, BlankZeroAndOtherUselessValuesAreAbsent)
{
  const TestFile file(plain({titled("  ", 0.0), tags(tag({{"ARTIST", " "}, {"PART_NUMBER", "0"}, {"DATE", "unknown"}, {"DISC", "x/2"}}, {30, {}}))}));
  EXPECT_EQ(file.summary(), Summary());
}

TEST(Matroska, TextIsTrimmedAndEndsAtAZero)
{
  EXPECT_EQ(TestFile(plain({tags(tag({{"TITLE", std::string("  Padded\0\0", 10)}}, {30, {}}))})).text("TITLE"), "Padded");
  EXPECT_EQ(TestFile(plain({tags(tag({{"TITLE", "\u3000\u5168\u89D2\u3000"}}, {30, {}}))})).text("TITLE"), "\u5168\u89D2");
}

TEST(Matroska, TheSegmentTellsWhenItWasMade)
{
  InfoOptions options;
  // Nanoseconds since 2001-01-01.
  options.more = element(0x4461, be64(1000000000ULL * 86400 * 31));
  EXPECT_EQ(TestFile(plain({info(options)})).text("CREATIONTIME"), "2001-02-01T00:00:00Z");
}

// The cover.

TEST(Matroska, TheAttachmentCalledCoverIsTheCover)
{
  TestFile file(plain({attachments(attachedFile("font.ttf", "application/x-truetype-font", "FF") + attachedFile("small_cover.jpg", "image/jpeg", "4") +
                                   attachedFile("cover_land.jpg", "image/jpeg", "5") + attachedFile("Cover.PNG", "image/png", "123"))}));
  EXPECT_EQ(file.cover(), "123");
  EXPECT_EQ(file.media->cover()->mimeType, "image/png");
  EXPECT_EQ(file.media->cover()->fileName, "Cover.PNG");
  EXPECT_EQ(file.media->cover()->type, tagcomp::PictureType::FrontCover);
  EXPECT_EQ(file.media->pictures().size(), 3U);
}

TEST(Matroska, AnAttachmentCanHaveADescription)
{
  const Data attached = element(0x61A7, element(0x467E, "The back") + element(0x466E, "back.jpg") + element(0x4660, "image/jpeg") + element(0x465C, "image"));
  TestFile file(plain({attachments(attached)}));
  ASSERT_EQ(file.media->pictures().size(), 1U);
  EXPECT_EQ(file.media->pictures()[0].description, "The back");
  EXPECT_EQ(file.media->pictures()[0].fileName, "back.jpg");
}

TEST(Matroska, WithoutACoverTheFirstImageIsTaken)
{
  TestFile file(plain({attachments(attachedFile("booklet.pdf", "application/pdf", "9") + attachedFile("front.jpg", "image/jpeg", "7") +
                                   attachedFile("back.jpg", "image/jpeg", "8"))}));
  EXPECT_EQ(file.cover(), "7");
}

TEST(Matroska, AttachmentsThatAreNoImagesAreNoPictures)
{
  TestFile file(plain({titled("Only text"), attachments(attachedFile("cover.ttf", "font/ttf", "1"))}));
  EXPECT_TRUE(file.media->pictures().empty());
  EXPECT_EQ(file.media->cover(), nullptr);
  EXPECT_EQ(file.summary(), Summary().title("Only text"));
}

TEST(Matroska, ACoverThatIsTooLargeGivesWayToASmallerOne)
{
  TestFile file(plain({attachments(attachedFile("cover.jpg", "image/jpeg", zeros(300)) + attachedFile("small_cover.jpg", "image/jpeg", "6"))}));
  ASSERT_NE(file.media->cover(256), nullptr);
  EXPECT_EQ(file.image(*file.media->cover(256)), "6");
  EXPECT_EQ(file.media->cover()->size, 300U);
}

TEST(Matroska, StructuresThatAreTooLargeAreAbsentAndTheRestIsRead)
{
  tagcomp::Options options;
  options.maxTagSize = 128;
  const TestFile file(plain({titled("Kept"), tags(tag({{"ARTIST", std::string(200, 'x')}}, {30, {}}))}), options);
  EXPECT_EQ(file.summary(), Summary().title("Kept"));
}

// Where the elements are.

TEST(Matroska, WhatIsBeforeTheClustersTakesOneRead)
{
  TestFile file(build::matroska::file({
    seekHead({"info", "tracks", "attachments", "tags"}),
    padding(32),
    {INFO, "info"},
    {tracks(), "tracks"},
    {ATTACHMENTS, "attachments"},
    {TAGS_OF_ALBUM_AND_TRACK, "tags"},
    cluster(300000),
  }));
  EXPECT_EQ(file.summary(), tagged());
  EXPECT_EQ(file.cover(), COVER);
  EXPECT_EQ(file.source.reads.size(), 1U);
  EXPECT_FALSE(file.source.hasRead(file.data.size() - 1));
}

TEST(Matroska, WhatIsBehindTheClustersIsFoundThroughTheSeekHead)
{
  TestFile file(build::matroska::file({
    seekHead({"info", "attachments", "tags"}),
    {INFO, "info"},
    tracks(),
    cluster(200000),
    cluster(200000),
    {ATTACHMENTS, "attachments"},
    {TAGS_OF_ALBUM_AND_TRACK, "tags"},
  }));
  EXPECT_EQ(file.summary(), tagged());
  EXPECT_EQ(file.cover(), COVER);
  EXPECT_FALSE(file.source.hasRead(250000));
}

TEST(Matroska, ASeekHeadCanPointToAnother)
{
  TestFile file(build::matroska::file({
    seekHead({"info", "trailing"}),
    {INFO, "info"},
    cluster(150000),
    {TAGS_OF_ALBUM_AND_TRACK, "tags"},
    {ATTACHMENTS, "attachments"},
    seekHead({"tags", "attachments"}, "trailing"),
  }));
  EXPECT_EQ(file.summary(), tagged());
  EXPECT_EQ(file.cover(), COVER);
}

TEST(Matroska, ALiveRecordingIsReadThroughItsSeekHead)
{
  FileOptions options;
  options.unknownSegmentSize = true;
  TestFile file(build::matroska::file({
    seekHead({"info", "attachments", "tags"}),
    {INFO, "info"},
    {ATTACHMENTS, "attachments"},
    unknownSizeElement(0x1F43B675, media(120000)),
    {TAGS_OF_ALBUM_AND_TRACK, "tags"},
  }, options));
  EXPECT_EQ(file.summary(), tagged());
  EXPECT_EQ(file.cover(), COVER);
}

TEST(Matroska, TagsBehindTheClustersWithoutASeekHeadAreNotSearched)
{
  TestFile file(build::matroska::file({INFO, ATTACHMENTS, cluster(100000), TAGS_OF_ALBUM_AND_TRACK}));
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").duration(301000));
  EXPECT_EQ(file.cover(), COVER);
}

TEST(Matroska, ASeekEntryIsOnlyBelievedIfTheElementIsThere)
{
  const TestFile file(build::matroska::file({
    seekHead({"info", "not tags"}, {}, {{"not tags", TAGS}}),
    {INFO, "info"},
    {cluster(90000), "not tags"},
    TAGS_OF_ALBUM_AND_TRACK,
  }));
  EXPECT_EQ(file.summary(), Summary().title("Digital Love").duration(301000));
}

TEST(Matroska, AttachmentsCostNothingUntilPicturesAreAskedFor)
{
  TestFile file(build::matroska::file({
    seekHead({"info", "tags", "attachments"}),
    {INFO, "info"},
    {TAGS_OF_ALBUM_AND_TRACK, "tags"},
    cluster(300000),
    {ATTACHMENTS, "attachments"},
  }));
  const std::size_t attachmentsAt = file.data.size() - ATTACHMENTS.size();
  EXPECT_EQ(file.summary(), tagged());
  EXPECT_EQ(file.source.reads.size(), 1U);
  EXPECT_FALSE(file.source.hasRead(attachmentsAt));
  EXPECT_EQ(file.cover(), COVER);
  EXPECT_EQ(file.source.reads.size(), 2U);
}

TEST(Matroska, OnlyTheImageThatIsAskedForIsRead)
{
  TestFile file(plain({attachments(attachedFile("font.ttf", "font/ttf", media(500000)) + attachedFile("cover.jpg", "image/jpeg", media(100000)) +
                                   attachedFile("back.jpg", "image/jpeg", media(400000)))}));
  EXPECT_EQ(file.cover(), media(100000));
  EXPECT_LT(file.source.bytesRead(), 400000U);
}

// Damaged files, and files made to take long.

TEST(Matroska, OtherFilesAreNotRead)
{
  FileOptions options;
  options.docType = "notmatroska";
  EXPECT_FALSE(TestFile(plain({titled("Not Matroska")}, options)));
  EXPECT_FALSE(TestFile(ebmlHeader()));
  EXPECT_FALSE(TestFile(unknownSizeElement(0x1A45DFA3, element(0x4282, "matroska")))) << "where the segment begins is not known";
  options.docType = "webm";
  EXPECT_TRUE(TestFile(plain({titled("WebM")}, options)));
}

TEST(Matroska, AFileThatDeclaresNothingHasNoTags)
{
  const TestFile file(plain({info({}), tracks()}));
  ASSERT_TRUE(file);
  EXPECT_TRUE(file.media->tags().empty());
  EXPECT_EQ(file.media->duration(), std::nullopt);
}

TEST(Matroska, TheTagsBeforeADamagedOneAreKept)
{
  const TestFile file(plain({tags(tag({{"TITLE", "Before"}}, {30, {}}) + bytes({0x73, 0x73, 0, 0}))}));
  EXPECT_EQ(file.text("TITLE"), "Before");
}

TEST(Matroska, AFileThatWasCutOffKeepsWhatIsWhole)
{
  Data data = build::matroska::file({titled("Before the cut"), tags(tag({{"ARTIST", "Lost"}}, {30, {}}))});
  data.resize(data.size() - 4);
  EXPECT_EQ(TestFile(data).summary(), Summary().title("Before the cut"));
}

TEST(Matroska, PaddingDoesNotCostAReadEach)
{
  constexpr int COUNT = 2000;
  Data voids;
  for(int i = 0; i < COUNT; ++i)
    voids += padding(0);

  TestFile inAttachments(plain({INFO, attachments(voids + attachedFile("cover.jpg", "image/jpeg", COVER))}), exactReads());
  EXPECT_EQ(inAttachments.cover(), "");
  EXPECT_LT(inAttachments.source.reads.size(), 400U);

  TestFile inFile(plain({INFO, attachments(element(0x61A7, voids + element(0x466E, "cover.jpg") + element(0x4660, "image/jpeg") + element(0x465C, COVER)))}), exactReads());
  EXPECT_EQ(inFile.cover(), "");
  EXPECT_LT(inFile.source.reads.size(), 200U);

  const TestFile atTopLevel(plain({voids, INFO}), exactReads());
  EXPECT_EQ(atTopLevel.summary(), Summary());
  EXPECT_LT(atTopLevel.source.reads.size(), 200U);
}

TEST(Matroska, FalseSeekEntriesDoNotCostAReadEach)
{
  std::vector<std::string> targets {"info", "tags"};
  std::map<std::string, std::uint32_t> claims;
  std::vector<Child> children;
  for(int i = 0; i < 2000; ++i) {
    const std::string label = "decoy " + std::to_string(i);
    targets.push_back(label);
    claims[label] = TAGS;
    children.emplace_back(padding(0), label);
  }
  children.insert(children.begin(), {seekHead(targets, {}, claims), {INFO, "info"}, cluster(1000), {TAGS_OF_ALBUM_AND_TRACK, "tags"}});
  const TestFile file(build::matroska::file(children), exactReads());
  EXPECT_EQ(file.text("ARTIST"), "Daft Punk");
  EXPECT_LT(file.source.reads.size(), 200U);
}
