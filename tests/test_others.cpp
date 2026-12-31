// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/id3.h"
#include "support/others.h"
#include "support/testfile.h"

using namespace build;

namespace {

const Data COVER = media(2000);

}  // namespace

// The Core Audio Format.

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

// Flash Video.

TEST(Flv, ThePropertiesOfOnMetaDataAreTags)
{
  const TestFile file(flv::file({
    flv::onMetaData(flv::array({{"duration", flv::number(301.5)}, {"width", flv::number(320)}, {"stereo", flv::boolean(true)},
                                {"keyframes", flv::object({{"times", flv::strictArray({flv::number(0), flv::number(2)})}})}, {"title", flv::string("Clip")},
                                {"artist", flv::string("Camera")}, {"album", flv::string("Holiday")}, {"album_artist", flv::string("Family")}, {"genre", flv::string("Home video")},
                                {"date", flv::string("2019")}, {"track", flv::string("2/9")}, {"disc", flv::string("1/1")}})),
    flv::tag(9, media(200000)),
  }));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Flv);
  EXPECT_EQ(file.summary(), Summary().title("Clip").artist("Camera").album("Holiday").albumArtist("Family").genre("Home video").year(2019).track(2).disc(1).duration(301500));
  EXPECT_EQ(file.source.reads.size(), 1U);
}

TEST(Flv, AnObjectIsReadLikeAnArrayAndALiveStreamHasNoLength)
{
  EXPECT_EQ(TestFile(flv::file({flv::onMetaData(flv::object({{"duration", flv::number(0)}, {"Title", flv::string("Live")}, {"author", flv::string("Station")}}))})).summary(),
            Summary().title("Live").artist("Station"));
}

TEST(Flv, ValuesOfOtherTypesAreSkipped)
{
  const Data null = byte(5);
  const Data undefined = byte(6);
  const Data reference = byte(7) + be16(1);
  const Data date = byte(0x0B) + zeros(10);
  const Data longString = byte(0x0C) + be32(4) + "Long";
  const TestFile file(flv::file({flv::onMetaData(flv::array({{"a", null}, {"b", undefined}, {"c", reference}, {"d", date}, {"e", flv::array({{"title", flv::string("Nested")}})},
                                                             {"title", longString}, {"artist", flv::string("Behind them")}}))}));
  EXPECT_EQ(file.summary(), Summary().title("Long").artist("Behind them"));
}

TEST(Flv, WhenAFileWasMadeIsNotTheDateOfTheWork)
{
  const TestFile file(flv::file({flv::onMetaData(flv::array({{"creationdate", flv::string("Mon Aug 13 12:37:55 2007")}}))}));
  EXPECT_EQ(file.text("CREATIONTIME"), "Mon Aug 13 12:37:55 2007");
  EXPECT_EQ(file.media->tags().year(), std::nullopt);
}

TEST(Flv, WhatComesBeforeADamagedValueIsKept)
{
  const Data title = byte(8) + be32(2) + be16(5) + "title" + flv::string("Kept");
  const Data artist = be16(6) + "artist";
  const std::vector<std::pair<std::string, Data>> endings {
    {"a value of an unknown type", artist + byte(0x42)},
    {"a number that is cut off", artist + byte(0) + zeros(7)},
    {"a string without a whole length", artist + byte(2) + zeros(1)},
    {"a string that is cut off", artist + byte(2) + be16(5) + "Some"},
    {"an array without a whole count", artist + byte(0x0A) + zeros(3)},
    {"an array that is cut off", artist + byte(0x0A) + be32(2) + flv::number(1)},
    {"a list of properties without a whole count", artist + byte(8) + zeros(3)},
    {"a name that is cut off", be16(6) + "art"},
    {"nothing, not even an end", {}},
  };
  for(const auto &[what, ending] : endings)
    EXPECT_EQ(TestFile(flv::file({flv::onMetaData(title + ending)})).summary(), Summary().title("Kept")) << what;
}

TEST(Flv, OtherCallsAndFarAwayTagsAreNotRead)
{
  EXPECT_EQ(TestFile(flv::file({flv::tag(8, media(100)), flv::tag(18, flv::string("onCuePoint"))})).summary(), Summary());
  std::vector<Data> tags(1000, flv::tag(8, zeros(10)));
  tags.push_back(flv::onMetaData(flv::array({{"title", flv::string("Too far")}})));
  const TestFile file(flv::file(tags), exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 50U);
}

TEST(Flv, ValuesNestedTooDeepEndTheTag)
{
  Data deep = flv::number(1);
  for(int i = 0; i < 10000; ++i)
    deep = flv::strictArray({deep}).substr(0, 5) + (i % 1000 == 0 ? deep : std::move(deep));
  EXPECT_EQ(TestFile(flv::file({flv::onMetaData(flv::array({{"title", flv::string("Before")}, {"deep", deep}, {"artist", flv::string("Behind")}}))})).summary(), Summary().title("Before"));
}

// RealMedia.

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

// OpenMG audio.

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

// Standard MIDI Files.

TEST(Midi, TheTempoTimesTheFileUpToTheEndOfTheLongestTrack)
{
  // Two quarters of 500 ms, two of 250 ms, and one more until the end of the second track.
  const TestFile file(midi::file(1, {
    midi::meta(0, 3, "Sequence name") + midi::meta(0, 2, "(c) 2004") + midi::meta(0, 1, "A text") + midi::tempo(0, 500000) + midi::tempo(960, 250000) + midi::end(),
    midi::meta(0, 3, "Piano") + midi::event(0, {0x90, 60, 100}) + midi::event(1920, {0x80, 60, 0}) + midi::end(480),
  }));
  EXPECT_EQ(file.media->format(), tagcomp::Format::Midi);
  EXPECT_EQ(file.summary(), Summary().title("Sequence name").duration(1750));
  EXPECT_EQ(file.text("COPYRIGHT"), "(c) 2004");
  EXPECT_EQ(file.text("COMMENT"), "A text");
}

TEST(Midi, WithoutATempoAQuarterTakesHalfASecond)
{
  EXPECT_EQ(TestFile(midi::file(0, {midi::event(0, {0x90, 60, 100}) + midi::event(960, {0x80, 60, 0}) + midi::end()}, 96)).summary(), Summary().duration(5000));
}

TEST(Midi, EventsCanLeaveOutTheirStatus)
{
  const Data track = midi::event(0, {0x90, 60, 100}) + midi::event(96, {60, 0}) + midi::event(0, {0xC0, 5}) + midi::event(96, {6}) + midi::number(0) + bytes({0xF0, 3, 0x7E, 0x7F, 0xF7}) +
                     midi::meta(0, 6, "A marker") + midi::event(96, {7}) + midi::end(96);
  EXPECT_EQ(TestFile(midi::file(0, {track}, 96)).summary(), Summary().duration(2000));
}

TEST(Midi, TimeCanBeCountedInPictures)
{
  const Data track = midi::event(0, {0x90, 60, 100}) + midi::event(3000, {0x80, 60, 0}) + midi::end();
  EXPECT_EQ(TestFile(midi::file(0, {track}, 0xE728)).summary(), Summary().duration(3000)) << "25 a second with 40 ticks";
  EXPECT_EQ(TestFile(midi::file(0, {track}, 0xE364)).summary(), Summary().duration(1001)) << "29.97 a second with 100 ticks";
}

TEST(Midi, TimeThatIsNotDividedIsNoLength)
{
  const Data track = midi::event(0, {0x90, 60, 100}) + midi::end(960);
  EXPECT_EQ(TestFile(midi::file(0, {track}, 0)).summary(), Summary());
  EXPECT_EQ(TestFile(midi::file(0, {track}, 0xE700)).summary(), Summary());
}

TEST(Midi, OtherChunksAreSkippedButNotForever)
{
  const Data tracks = midi::file(1, {midi::event(0, {0x90, 60, 100}) + midi::end(960)}, 96);
  const Data header = tracks.substr(0, 14);
  const Data track = tracks.substr(14);
  EXPECT_EQ(TestFile(header + midi::chunk("XFIH", "other") + track).summary(), Summary().duration(5000));
  Data others;
  for(int i = 0; i < 5000; ++i)
    others += midi::chunk("XFIH", {});
  const TestFile file(header + others + track, exactReads());
  EXPECT_EQ(file.summary(), Summary());
  EXPECT_LT(file.source.reads.size(), 100U);
}

TEST(Midi, ALargeFileIsReadWhole)
{
  Data track = midi::event(0, {0x90, 60, 100});
  for(int i = 0; i < 24000; ++i)
    track += midi::event(1, {i % 2 ? 0x90U : 0x80U, 60, 100});
  EXPECT_EQ(TestFile(midi::file(0, {track + midi::end()}, 96)).summary(), Summary().duration(125000));
}

TEST(Midi, ATrackWithoutAnEndPlaysToItsLastEvent)
{
  EXPECT_EQ(TestFile(midi::file(0, {midi::event(0, {0x90, 60, 100}) + midi::event(960, {0x80, 60, 0})}, 96)).summary(), Summary().duration(5000));
}

TEST(Midi, ANumberThatIsTooLongEndsTheTrack)
{
  const Data start = midi::meta(0, 3, "Title") + midi::event(960, {0x90, 60, 100});
  const Data tooLong = bytes({0xFF, 0xFF, 0xFF, 0xFF, 0x7F});
  for(const Data &damaged : {tooLong, midi::number(0) + byte(0xF0) + tooLong, midi::number(0) + bytes({0xFF, 1}) + tooLong})
    EXPECT_EQ(TestFile(midi::file(0, {start + damaged + midi::event(9600, {60, 0}) + midi::end()}, 96)).summary(), Summary().title("Title").duration(5000));
}

TEST(Midi, ATrackTheSourceDoesNotGiveLeavesTheLengthOpen)
{
  const Data first = midi::meta(0, 3, "Title") + midi::end(96);
  const Data second = midi::event(0, {0x90, 60, 100}) + Data(70000, '\0') + midi::end(96);
  const TestFile file(midi::file(1, {first, second}, 96), {}, 1);
  EXPECT_EQ(file.summary(), Summary().title("Title"));
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Midi, ATrackWhoseHeaderTheSourceDoesNotGiveLeavesTheLengthOpen)
{
  const Data first = midi::meta(0, 3, "Title") + midi::end(96);
  const Data second = midi::event(0, {0x90, 60, 100}) + midi::end(960);
  const Data data = midi::file(1, {first, second}, 96);
  EXPECT_EQ(TestFile(data, exactReads()).summary(), Summary().title("Title").duration(5000));
  // The start, the rest of the header of the first track, and its events.
  const TestFile file(data, exactReads(), 3);
  EXPECT_EQ(file.source.refused, 1U);
  EXPECT_EQ(file.summary(), Summary().title("Title"));
  EXPECT_FALSE(file.media->isComplete());
}

TEST(Midi, TextThatIsTooLargeIsAbsent)
{
  tagcomp::Options options;
  options.maxTagSize = 128;
  const auto file = [](const Data &events) { return midi::file(0, {events + midi::end(96)}, 96); };
  EXPECT_EQ(TestFile(file(midi::meta(0, 3, std::string(200, 'x')) + midi::meta(0, 3, "Title")), options).summary(), Summary().title("Title").duration(500));
  Data many;
  for(int i = 0; i < 100; ++i)
    many += midi::meta(0, 1, std::string(100, 'x'));
  EXPECT_EQ(TestFile(file(many), options).media->tags().size(), 20U) << "16 times as much in all";
}
