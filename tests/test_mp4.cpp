// SPDX-License-Identifier: LGPL-2.1-only
#include <gtest/gtest.h>

#include "support/id3.h"
#include "support/mp4.h"
#include "support/testfile.h"

using namespace build;
using namespace build::mp4;

namespace {

MovieHeader lasting(std::uint32_t timeScale, std::uint64_t duration, unsigned version = 0)
{
  MovieHeader header;
  header.timeScale = timeScale;
  header.duration = duration;
  header.version = version;
  return header;
}

/// A file of one minute with \p userData, and \p more next to it in the movie box, behind the media.
Data file(const Data &userData, const Data &more = {})
{
  return ftyp() + mdat(2000) + moov(mvhd(lasting(600, 36000)) + trak(500) + udta(userData) + more);
}

Summary minute() { return Summary().duration(60000); }

/// The 3GPP boxes of a string in UTF-8.
Data assetText(const Data &type, const std::string &text) { return asset(type, text + '\0'); }

const Data JPEG = bytes({0xFF, 0xD8, 0xFF, 0xE0}) + media(200);

}  // namespace

TEST(Mp4, AnItunesItemListHasEveryField)
{
  const TestFile file(::file(itunes(item("\251nam", "Holiday") + item("\251ART", "Camera") + item("\251alb", "Summer") + item("aART", "Family") + item("\251gen", "Home video") +
                                    item("\251day", "2019-08-01T10:00:00Z") + position("trkn", 3, 12) + position("disk", 1, 0))));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Mp4);
  EXPECT_EQ(file.summary(), minute().title("Holiday").artist("Camera").album("Summer").albumArtist("Family").genre("Home video").year(2019).track(3).disc(1));
  EXPECT_EQ(file.text("TRACKNUMBER"), "3/12");
  EXPECT_EQ(file.text("DISCNUMBER"), "1");
  EXPECT_EQ(file.media->tags().find("TITLE")->nativeName, "\u00A9nam");
}

TEST(Mp4, ItemsCanHaveSeveralValuesAndNamesOfTheirOwn)
{
  const TestFile file(::file(itunes(box("\251ART", data(1, "One") + data(1, "Two")) + freeForm("com.apple.iTunes", "MOOD", "Calm") + box("tmpo", data(21, be16(120))) +
                                    box("cpil", data(21, byte(1))) + box("abcd", data(1, "What is this")))));
  EXPECT_EQ(file.media->tags().values("ARTIST"), (std::vector<std::string> {"One", "Two"}));
  EXPECT_EQ(file.text("MOOD"), "Calm");
  EXPECT_EQ(file.media->tags().find("MOOD")->nativeName, "----:com.apple.iTunes:MOOD");
  EXPECT_EQ(file.text("BPM"), "120");
  EXPECT_EQ(file.text("COMPILATION"), "1");
  const auto &all = file.media->tags();
  EXPECT_TRUE(std::any_of(all.begin(), all.end(), [](const auto &tag) { return tag.nativeName == "abcd" && tag.name.empty() && tag.value == "What is this"; }));
}

TEST(Mp4, ItemsAreReadWhateverTypeOfTextTheyState)
{
  // None, UTF-8 and UTF-16 for sorting. Some writers have put Latin-1 there.
  const TestFile file(::file(itunes(box("\251nam", data(0, "Title")) + box("\251ART", data(4, "Artist")) + box("\251alb", data(5, utf16be("Album"))) + box("aART", data(1, "Caf\xE9")) +
                                    box("\251day", data(2, "\xFE\xFF" + utf16be("2011"))))));
  EXPECT_EQ(file.summary(), minute().title("Title").artist("Artist").album("Album").albumArtist("Caf\u00E9").year(2011));
}

TEST(Mp4, ItemsCanBeNumbers)
{
  const TestFile file(::file(itunes(box("tmpo", data(0, be16(120))) + box("cpil", data(0, byte(1))) + box("rtng", data(21, byte(0xFF))) + box("sfID", data(22, be32(0xFFFFFFFF))) +
                                    box("plID", data(74, be64(5))) + box("long", data(21, zeros(9))) + box("bina", data(0, "abc")))));
  EXPECT_EQ(file.text("BPM"), "120");
  EXPECT_EQ(file.text("COMPILATION"), "1");
  std::vector<std::string> others;
  for(const tagcomp::Tag &tag : file.media->tags()) {
    if(tag.name.empty())
      others.push_back(tag.nativeName + '=' + tag.value);
  }
  EXPECT_EQ(others, (std::vector<std::string> {"rtng=-1", "sfID=4294967295", "plID=5"}));
}

TEST(Mp4, AnItemListCanBeLong)
{
  Data items;
  for(int i = 0; i < 200; ++i)
    items += freeForm("com.apple.iTunes", "ITEM " + std::to_string(i), "Value");
  EXPECT_EQ(TestFile(file(itunes(items + item("\251nam", "Behind them")))).text("TITLE"), "Behind them");
}

TEST(Mp4, AGenreCanBeANumber)
{
  EXPECT_EQ(TestFile(file(itunes(box("gnre", data(0, be16(18)))))).text("GENRE"), "Rock");
  EXPECT_EQ(TestFile(file(itunes(box("gnre", data(0, be16(0)))))).text("GENRE"), "");
  EXPECT_EQ(TestFile(file(itunes(box("gnre", data(0, be16(18))) + item("\251gen", "Words")))).text("GENRE"), "Words");
  EXPECT_EQ(TestFile(file(itunes(box("gnre", data(1, "Words"))))).text("GENRE"), "Words");
}

TEST(Mp4, QuickTimeMetadataIsNamedByKeys)
{
  // As Apple's devices write it, with a namespace, and as FFmpeg does, without one and inside the user data.
  const TestFile apple(file({}, quickTime({{"com.apple.quicktime.make", "Apple"}, {"com.apple.quicktime.title", "Beach"}, {"com.apple.quicktime.author", "Me"},
                                           {"com.apple.quicktime.creationdate", "2021-07-04T12:00:00+0900"}})));
  EXPECT_EQ(apple.summary(), minute().title("Beach").artist("Me").year(2021));
  EXPECT_EQ(apple.text("MAKE"), "Apple");
  const TestFile ffmpeg(file(quickTime({{"title", "Beach"}, {"artist", "Me"}, {"album", "Trips"}, {"album_artist", "Family"}, {"track", "2"}})));
  EXPECT_EQ(ffmpeg.summary(), minute().title("Beach").artist("Me").album("Trips").albumArtist("Family").track(2));
}

TEST(Mp4, QuickTimeUserDataAreStrings)
{
  for(const bool sizeCountsAll : {false, true}) {
    const TestFile file(::file(userText("\251nam", "Clip", UND, sizeCountsAll) + userText("\251aut", "Camera", UND, sizeCountsAll) + userText("\251alb", "Holiday", UND, sizeCountsAll) +
                               userText("\251day", "2019", UND, sizeCountsAll) + userText("\251gen", "Home", UND, sizeCountsAll)));
    EXPECT_EQ(file.summary(), minute().title("Clip").artist("Camera").album("Holiday").genre("Home").year(2019)) << sizeCountsAll;
  }
}

TEST(Mp4, UserDataUnderAnIsoLanguageIsUnicode)
{
  const TestFile file(::file(userText("\251nam", "\xFE\xFF" + utf16be("\u6771\u4EAC"), JPN) + userText("\251alb", "Caf\u00E9", JPN) + userText("\251ART", "Caf\xE9", JPN)));
  EXPECT_EQ(file.summary(), minute().title("\u6771\u4EAC").album("Caf\u00E9")) << "what is no UTF-8 is left out";
  EXPECT_EQ(file.media->tags().find("TITLE")->language, "jpn");
}

TEST(Mp4, UserDataUnderAWesternMacLanguageIsMacRomanOrUtf8)
{
  const TestFile file(::file(userText("\251nam", "Caf\x8E", MAC_ENGLISH) + userText("\251alb", "Cr\u00E8me br\u00FBl\u00E9" "e", MAC_ENGLISH) +
                             userText("\251gen", "Dr\x99le", MAC_UNSPECIFIED)));
  EXPECT_EQ(file.summary(), minute().title("Caf\u00E9").album("Cr\u00E8me br\u00FBl\u00E9" "e").genre("Dr\u00F4le"));
}

TEST(Mp4, UserDataInAnotherScriptOfTheMacIsLeftOut)
{
  const TestFile file(::file(userText("\251nam", "\x93\x8C\x8B\x9E", MAC_JAPANESE) + userText("\251ART", "Camera", MAC_JAPANESE)));
  EXPECT_EQ(file.summary(), minute().artist("Camera"));
}

TEST(Mp4, TheUpperHalfOfMacRomanIsApples)
{
  // The first and last characters of each row of the table, and the ones Apple has changed.
  const std::vector<std::pair<unsigned, std::string>> characters {
    {0x80, "\u00C4"}, {0x8F, "\u00E8"}, {0x90, "\u00EA"}, {0x9F, "\u00FC"}, {0xA0, "\u2020"}, {0xAF, "\u00D8"}, {0xB0, "\u221E"}, {0xBF, "\u00F8"}, {0xC0, "\u00BF"},
    {0xCF, "\u0153"}, {0xD0, "\u2013"}, {0xDB, "\u20AC"}, {0xDF, "\uFB02"}, {0xE0, "\u2021"}, {0xEF, "\u00D4"}, {0xF0, "\uF8FF"}, {0xFF, "\u02C7"},
  };
  for(const auto &[code, character] : characters)
    EXPECT_EQ(TestFile(file(userText("\251nam", byte(code) + "x", MAC_ENGLISH))).text("TITLE"), character + "x") << code;
}

TEST(Mp4, ThreeGppAssetsAreBoxes)
{
  const TestFile file(::file(asset("titl", "\xFE\xFF" + utf16be("\u6771\u4EAC") + zeros(2), JPN) + assetText("auth", "Author") + assetText("perf", "Performer") +
                             asset("albm", std::string("Holiday\0\4", 9)) + assetText("gnre", "Home") + fullBox("yrrc", be16(2018))));
  EXPECT_EQ(file.summary(), minute().title("\u6771\u4EAC").artist("Performer").album("Holiday").genre("Home").year(2018).track(4));
  EXPECT_EQ(file.media->tags().find("TITLE")->language, "jpn");
  EXPECT_EQ(TestFile(::file(assetText("auth", "Author"))).summary(), minute().artist("Author"));
}

TEST(Mp4, AnId3TagCanBeInABoxOfItsOwn)
{
  const Data tag = id3::tag(3, id3::text(3, "TIT2", "Of ID3") + id3::text(3, "TPE1", "Artist") + id3::picture(3, 3, "image"));
  TestFile file(::file({}, fullBox("meta", handler("ID32") + fullBox("ID32", be16(UND) + tag))));
  EXPECT_EQ(file.summary(), minute().title("Of ID3").artist("Artist"));
  EXPECT_EQ(file.cover(), "image");
}

TEST(Mp4, TheFormsOfTagsHaveAnOrder)
{
  const TestFile file(::file(itunes(item("\251nam", "Of the item list")) + userText("\251nam", "Of the user data") + userText("\251ART", "Artist of the user data") +
                               assetText("titl", "Of 3GPP") + assetText("perf", "Artist of 3GPP") + assetText("albm", "Album of 3GPP"),
                             quickTime({{"com.apple.quicktime.title", "Of the keys"}, {"com.apple.quicktime.genre", "Genre of the keys"}})));
  EXPECT_EQ(file.summary(), minute().title("Of the item list").artist("Artist of the user data").album("Album of 3GPP").genre("Genre of the keys"));
}

TEST(Mp4, ASecondUserDataBoxIsReadAsWell)
{
  TestFile file(ftyp() + moov(mvhd(lasting(1000, 5000)) + udta(itunes({})) + udta(itunes(item("\251nam", "Title") + cover(JPEG)) + assetText("perf", "Artist"))));
  EXPECT_EQ(file.summary(), Summary().title("Title").artist("Artist").duration(5000));
  EXPECT_EQ(file.cover(), JPEG);
}

TEST(Mp4, AnItemCanBeWhereAUserDataStringBelongs)
{
  EXPECT_EQ(TestFile(file(item("\251nam", "Boxed title"))).summary(), minute().title("Boxed title"));
}

TEST(Mp4, AUserDataStringCanStartLikeAnItem)
{
  for(const std::string title : {"data", "database", "data \u6771\u4EAC"}) {
    for(const bool sizeCountsAll : {false, true}) {
      for(const unsigned language : {UND, MAC_ENGLISH})
        EXPECT_EQ(TestFile(file(userText("\251nam", title, language, sizeCountsAll))).summary(), minute().title(title)) << sizeCountsAll << language;
    }
  }
  const std::string large(300000, 'x');
  EXPECT_EQ(TestFile(file(item("\251nam", large))).text("TITLE"), large) << "an item whose size starts like that of a string";
}

TEST(Mp4, TheMovieHeaderHasTheLength)
{
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(90000, 90000ULL * 7200, 1)))).summary(), Summary().duration(7200000));
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(600, 0xFFFFFFFF)))).summary(), Summary()) << "every bit set means unknown";
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(0, 36000)))).summary(), Summary());
}

TEST(Mp4, TheMovieHeaderTellsWhenItWasMade)
{
  MovieHeader header = lasting(600, 600);
  header.created = 2082844800ULL + 1588748889ULL;
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(header))).text("CREATIONTIME"), "2020-05-06T07:08:09Z");
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(header))).media->tags().year(), std::nullopt) << "the year of a file is that of its tags";
  header.created = 0;
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(header))).text("CREATIONTIME"), "");
}

TEST(Mp4, AFragmentedFileHasItsLengthElsewhere)
{
  const Data fragments = box("moof", zeros(8)) + mdat(100);
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(1000, 0)) + box("mvex", fullBox("mehd", be32(5000)))) + fragments).summary(), Summary().duration(5000));
  const Data index = fullBox("sidx", be32(1) + be32(48000) + be32(0) + be32(0) + be16(0) + be16(2) + be32(100) + be32(48000) + be32(0) + be32(100) + be32(24000) + be32(0));
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(1000, 0))) + index + fragments).summary(), Summary().duration(1500));
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(1000, 0))) + fragments + index).summary(), Summary()) << "an index behind the media is that of something else";
}

TEST(Mp4, TheHeaderOfAFragmentedFileCanBeThatOfItsFirstPart)
{
  const Data header = mvhd(lasting(1000, 5000));
  const Data fragments = box("moof", zeros(8)) + mdat(100) + box("moof", zeros(8)) + mdat(100);
  const Data goesOn = moov(header + box("mvex", box("trex", zeros(24))));
  EXPECT_EQ(TestFile(ftyp() + goesOn + mdat(100) + fragments).summary(), Summary());
  EXPECT_EQ(TestFile(ftyp() + mdat(100) + goesOn + fragments).summary(), Summary());
  EXPECT_EQ(TestFile(ftyp() + goesOn + fragments).summary(), Summary().duration(5000)) << "it has no part of its own";
  EXPECT_EQ(TestFile(ftyp() + goesOn + mdat(100) + box("free")).summary(), Summary().duration(5000)) << "no fragment follows";
  EXPECT_EQ(TestFile(ftyp() + mdat(100) + goesOn).summary(), Summary().duration(5000));
  EXPECT_EQ(TestFile(ftyp() + moov(header) + mdat(100)).summary(), Summary().duration(5000));

  const Data stated = moov(header + box("mvex", fullBox("mehd", be32(9000)) + box("trex", zeros(24))));
  EXPECT_EQ(TestFile(ftyp() + stated + mdat(100) + fragments).summary(), Summary().duration(9000)) << "the length with all fragments";

  // The first part is behind what is read at once, and the source does not give what follows it.
  const TestFile file(ftyp() + goesOn + mdat(200000) + fragments, {}, 1);
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Mp4, AnIndexOfASegmentIsNotThatOfTheFile)
{
  const Data start = ftyp() + moov(mvhd(lasting(1000, 0)));
  // One second of media, and an index of it that starts so many bytes behind the index.
  const Data fragment = box("moof", zeros(8)) + mdat(1000);
  const auto index = [&](unsigned version, std::size_t offset, unsigned kind = 0) {
    const int width = version == 0 ? 4 : 8;
    return fullBox("sidx", be32(1) + be32(48000) + big(0, width) + big(offset, width) + be16(0) + be16(1) + be32(kind << 31 | fragment.size()) + be32(48000) + be32(0), version);
  };
  const Data randomAccess = box("mfra", zeros(100));
  for(const unsigned version : {0U, 1U}) {
    SCOPED_TRACE(version);
    const Data segment = index(version, 0) + fragment;
    EXPECT_EQ(TestFile(start + segment).summary(), Summary().duration(1000));
    EXPECT_EQ(TestFile(start + segment + randomAccess).summary(), Summary().duration(1000));
    EXPECT_EQ(TestFile(start + index(version, 0, 1) + fragment).summary(), Summary().duration(1000)) << "of further indexes";
    EXPECT_EQ(TestFile(start + segment + segment).summary(), Summary());
    EXPECT_EQ(TestFile(start + segment + segment + randomAccess).summary(), Summary());
    EXPECT_EQ(TestFile(start + segment + box("styp", "msdh") + segment).summary(), Summary());
    EXPECT_EQ(TestFile(start + segment + fragment).summary(), Summary());
    // Two tracks have an index each, and the first of them skips the second.
    const Data tracks = index(version, index(version, 0).size()) + index(version, 0) + fragment;
    EXPECT_EQ(TestFile(start + tracks).summary(), Summary().duration(1000));
    EXPECT_EQ(TestFile(start + tracks + tracks).summary(), Summary());
  }

  const TestFile cut((start + index(0, 0) + fragment).substr(0, start.size() + 200));
  EXPECT_EQ(cut.summary(), Summary().duration(1000)) << "a file that is cut off keeps the length it states";
}

TEST(Mp4, TheLongestTrackTimesAFragmentedFile)
{
  const Data start = ftyp() + moov(mvhd(lasting(1000, 0)));
  const Data fragment = box("moof", zeros(8)) + mdat(1000);
  // An index of so many fragments, one second each, that starts so many bytes behind the index.
  const auto index = [&](std::uint32_t track, std::size_t fragments, std::size_t offset) {
    Data references;
    for(std::size_t i = 0; i < fragments; ++i)
      references += be32(fragment.size()) + be32(1000) + be32(0);
    return fullBox("sidx", be32(track) + be32(1000) + be32(0) + be32(offset) + be16(0) + be16(fragments) + references);
  };
  const Data fragments = fragment + fragment + fragment;
  // A track that ends after the first of three fragments, before and behind the one that goes on.
  const Data shortFirst = index(1, 1, index(2, 3, 0).size()) + index(2, 3, 0);
  const Data shortLast = index(1, 3, index(2, 1, 0).size()) + index(2, 1, 0);
  for(const Data &indexes : {shortFirst, shortLast}) {
    EXPECT_EQ(TestFile(start + indexes + fragments).summary(), Summary().duration(3000));
    EXPECT_EQ(TestFile(start + indexes + fragments + fragment).summary(), Summary()) << "neither is for the last fragment";
  }

  // The source gives the first index and not the second.
  const TestFile whole(start + shortFirst + fragments, exactReads());
  EXPECT_EQ(whole.summary(), Summary().duration(3000));
  for(std::size_t reads = 0; reads < whole.source.reads.size(); ++reads) {
    const TestFile file(whole.data, exactReads(), reads);
    EXPECT_TRUE(!file || file.summary() == Summary()) << reads;
  }
}

TEST(Mp4, ATrackCanHaveSeveralIndexes)
{
  const Data start = ftyp() + moov(mvhd(lasting(1000, 0)) + track(1));
  const Data fragment = box("moof", zeros(8)) + mdat(1000);
  const std::size_t indexSize = sidx(1, 0, 0, {{}}).size();
  // One index for each fragment, all of them before the first fragment. The clock is at an hour when they start.
  const auto indexes = [&](std::size_t count) {
    Data out;
    for(std::size_t i = 0; i < count; ++i)
      out += sidx(1, static_cast<std::uint32_t>(3600000 + 2000 * i), (count - 1 - i) * indexSize + i * fragment.size(), {{fragment.size(), 2000}});
    return out;
  };
  const auto fragments = [&](std::size_t count) {
    Data out;
    for(std::size_t i = 0; i < count; ++i)
      out += fragment;
    return out;
  };
  EXPECT_EQ(TestFile(start + indexes(3) + fragments(3)).summary(), Summary().duration(6000));
  EXPECT_EQ(TestFile(start + indexes(3) + fragments(4)).summary(), Summary());
  EXPECT_EQ(TestFile(start + indexes(200) + fragments(200)).summary(), Summary()) << "more than are looked at";

  Data damaged = indexes(3);
  damaged.replace(16, 4, zeros(4));
  EXPECT_EQ(TestFile(start + damaged + fragments(3)).summary(), Summary()) << "the first index has no time scale";

  // An index of these indexes, whose length is theirs once more.
  const Data parent = sidx(1, 3600000, 0, {{indexSize, 2000, true}, {indexSize, 2000, true}, {indexSize + 3 * fragment.size(), 2000, true}});
  EXPECT_EQ(TestFile(start + parent + indexes(3) + fragments(3)).summary(), Summary().duration(6000));
}

TEST(Mp4, ATrackCanStartLate)
{
  const Data fragment = box("moof", zeros(8)) + mdat(1000);
  const Data first = sidx(1, 0, sidx(2, 0, 0, {{}}).size(), {{fragment.size(), 5000}});
  const Data second = sidx(2, 3000, 0, {{fragment.size(), 4000}});
  EXPECT_EQ(TestFile(ftyp() + moov(mvhd(lasting(1000, 0)) + track(1) + track(2)) + first + second + fragment).summary(), Summary().duration(7000));
}

TEST(Mp4, ATrackWithoutAnIndexLeavesTheLengthOpen)
{
  const Data fragment = box("moof", zeros(8)) + mdat(1000);
  const Data index = sidx(7, 0, 0, {{fragment.size(), 5000}});
  const auto summary = [&](const Data &boxes) { return TestFile(ftyp() + moov(mvhd(lasting(1000, 0)) + boxes) + index + fragment).summary(); };
  for(const unsigned version : {0U, 1U}) {
    EXPECT_EQ(summary(track(7, version)), Summary().duration(5000)) << version;
    EXPECT_EQ(summary(track(7, version) + track(8, version)), Summary()) << version;
    EXPECT_EQ(summary(track(8, version) + track(7, version)), Summary()) << version;
  }
  EXPECT_EQ(summary(track(1)), Summary().duration(5000)) << "the index of the only track, by another number";
  EXPECT_EQ(summary(track(7) + trak(500)), Summary()) << "a track without a header";
  EXPECT_EQ(summary(track(7) + track(8) + box("mvex", fullBox("mehd", be32(6000)))), Summary().duration(6000)) << "the length that is stated for all of them";
}

TEST(Mp4, WhatDoesNotPlayCanFollowTheFragments)
{
  const Data fragment = box("moof", zeros(8)) + mdat(1000);
  const Data index = fullBox("sidx", be32(1) + be32(1000) + be32(0) + be32(0) + be16(0) + be16(1) + be32(fragment.size()) + be32(1000) + be32(0));
  const Data segment = index + fragment;
  const Data start = ftyp() + moov(mvhd(lasting(1000, 0))) + segment;
  const Data randomAccess = box("mfra", zeros(100));
  for(const Data &rest : {box("free", zeros(8)), box("free", zeros(8)) + randomAccess, box("skip") + box("uuid", zeros(20)) + randomAccess, randomAccess + box("free"), zeros(5)})
    EXPECT_EQ(TestFile(start + rest).summary(), Summary().duration(1000)) << rest.size();
  EXPECT_EQ(TestFile(start + box("free", zeros(8)) + segment).summary(), Summary());
  EXPECT_EQ(TestFile(start + box("emsg", zeros(20)) + fragment).summary(), Summary());
  Data padding;
  for(int i = 0; i < 2000; ++i)
    padding += box("free");
  const TestFile file(start + padding, exactReads());
  EXPECT_EQ(file.summary(), Summary()) << "nobody knows what is behind that";
  EXPECT_LT(file.source.reads.size(), 200U);
}

TEST(Mp4, WhatFollowsTheIndexHasToBeKnown)
{
  const Data index = fullBox("sidx", be32(1) + be32(1000) + be32(0) + be32(0) + be16(0) + be16(1) + be32(200008) + be32(5000) + be32(0));
  const Data data = ftyp() + moov(mvhd(lasting(1000, 0)) + udta(itunes(item("\251nam", "Title")))) + index + mdat(200000) + box("mfra", zeros(100));
  const TestFile whole(data);
  EXPECT_EQ(whole.summary(), Summary().title("Title").duration(5000));
  EXPECT_EQ(whole.source.reads.size(), 2U);
  const TestFile file(data, {}, 1);
  EXPECT_EQ(file.summary(), Summary().title("Title"));
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Mp4, TheFragmentsAreNotRead)
{
  Data fragments;
  for(int i = 0; i < 500; ++i)
    fragments += box("moof", zeros(8)) + mdat(100);
  const TestFile file(ftyp() + moov(mvhd(lasting(1000, 0)) + udta(itunes(item("\251nam", "Live")))) + fragments, exactReads());
  EXPECT_EQ(file.summary(), Summary().title("Live"));
  EXPECT_LT(file.source.reads.size(), 40U);
}

TEST(Mp4, ABoxCanBeLargerThan4GiB)
{
  const TestFile file(ftyp() + longBox("mdat", media(3000)) + moov(mvhd(lasting(1000, 5000)) + udta(userText("\251nam", "Large"))));
  EXPECT_EQ(file.summary(), Summary().title("Large").duration(5000));
}

TEST(Mp4, FilesCanStartWithOtherBoxes)
{
  for(const std::string type : {"wide", "free", "skip", "mdat", "pnot", "uuid"})
    EXPECT_EQ(TestFile(box(type, zeros(8)) + moov(udta(userText("\251nam", "Title")))).text("TITLE"), "Title") << type;
}

TEST(Mp4, TheCoverIsTheFirstImageOfItsItem)
{
  TestFile file(::file(itunes(item("\251nam", "Title") + box("covr", data(13, JPEG) + data(14, "PNG")))));
  EXPECT_EQ(file.cover(), JPEG);
  ASSERT_EQ(file.media->pictures().size(), 2U);
  EXPECT_EQ(file.media->pictures()[0].mimeType, "image/jpeg");
  EXPECT_EQ(file.media->pictures()[1].mimeType, "image/png");
  EXPECT_EQ(file.image(file.media->pictures()[1]), "PNG");
}

TEST(Mp4, ACoverStatesTheTypeOfItsImage)
{
  const std::vector<std::pair<std::uint32_t, std::string>> types {{12, "image/gif"}, {13, "image/jpeg"}, {14, "image/png"}, {27, "image/bmp"}, {0, ""}};
  for(const auto &[code, mimeType] : types) {
    TestFile file(::file(itunes(box("covr", data(code, "image")))));
    ASSERT_EQ(file.media->pictures().size(), 1U);
    EXPECT_EQ(file.media->pictures()[0].mimeType, mimeType) << code;
    EXPECT_EQ(file.cover(), "image");
  }
}

TEST(Mp4, NeitherTracksNorCoversAreReadUnasked)
{
  const Data large = media(300000);
  TestFile file(ftyp("qt  ") + mdat(400000) + moov(mvhd(lasting(1000, 10000)) + trak(150000) + trak(150000) +
                                                   udta(itunes(item("\251nam", "Poster") + cover(large) + item("\251ART", "Behind the cover")))));
  EXPECT_EQ(file.summary(), Summary().title("Poster").artist("Behind the cover").duration(10000));
  EXPECT_LE(file.source.reads.size(), 5U) << "the start, the movie, one for each track and one behind the cover";
  EXPECT_LE(file.source.bytesRead(), 5U * 65536);
  EXPECT_EQ(file.cover(), large);
}

TEST(Mp4, StringsThatAreTooLargeAreAbsent)
{
  tagcomp::Options options;
  options.maxTextSize = 128;
  EXPECT_EQ(TestFile(file(userText("\251nam", std::string(200, 'x')) + itunes(item("\251alb", "Album"))), options).summary(), minute().album("Album"));
}

TEST(Mp4, PaddingEndsTheWalks)
{
  Data padding;
  for(int i = 0; i < 2000; ++i)
    padding += box("free");
  const Data title = userText("\251nam", "Too far");
  for(const Data &data : {ftyp() + moov(padding + udta(title)), ftyp() + moov(udta(padding + title))}) {
    const TestFile file(data, exactReads());
    EXPECT_EQ(file.summary(), Summary());
    EXPECT_LT(file.source.reads.size(), 200U);
  }
  EXPECT_FALSE(TestFile(ftyp() + padding + moov(udta(title)), exactReads()));
}

TEST(Mp4, AFileWithoutAMovieIsNotRead)
{
  EXPECT_FALSE(TestFile(ftyp() + mdat(500)));
}

TEST(Mp4, AMovieThatSaysItIsLargerThanTheFileIsRead)
{
  Data data = file(itunes(item("\251nam", "Title")));
  const std::size_t moovAt = data.find("moov");
  data[moovAt - 4] = 0x7F;
  EXPECT_EQ(TestFile(data).summary(), minute().title("Title"));
}
