// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/midi.h"
#include "support/testfile.h"

using namespace build;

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
