// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/midi.h"
#include "support/formats/riff.h"
#include "support/testfile.h"

using namespace build;

namespace {

/// A track that plays five quarters, which take half a second each.
Data track(const std::string &name) { return midi::meta(0, 3, name) + midi::event(0, {0x90, 60, 100}) + midi::end(2400); }

Data rmi(const Data &chunks) { return riff::file("RMID", chunks); }

}  // namespace

TEST(RiffMidi, TheTracksAndInfoAreRead)
{
  const Data tracks = midi::file(1, {midi::meta(0, 3, "Tempo") + midi::meta(0, 2, "(c) 1994") + midi::tempo(0, 250000) + midi::end(), track("Piano")});
  const Data info = riff::info({{"INAM", "Sonata"}, {"IART", "Composer"}, {"ICMT", "A comment"}});
  for(const Data &chunks : {riff::chunk("data", tracks) + info, info + riff::chunk("data", tracks)}) {
    const TestFile file(rmi(chunks));
    EXPECT_EQ(file.media->format(), tagcomp::Format::RiffMidi);
    EXPECT_EQ(file.summary(), Summary().title("Sonata").artist("Composer").duration(1250));
    EXPECT_EQ(file.text("COPYRIGHT"), "(c) 1994");
    EXPECT_EQ(file.text("COMMENT"), "A comment");
    const auto &tags = file.media->tags();
    EXPECT_EQ(tags.size(), 5U) << "the name of the first track is there as well";
    EXPECT_EQ(tags[3].value, "Tempo");
    EXPECT_EQ(tags[3].form, tagcomp::TagForm::MidiEvents);
  }
}

TEST(RiffMidi, WithoutInfoTheNameOfTheTrackIsTheTitle)
{
  EXPECT_EQ(TestFile(rmi(riff::chunk("data", midi::file(0, {track("Piano")})))).summary(), Summary().title("Piano").duration(2500));
}

TEST(RiffMidi, WhatFollowsTheTracksIsNotPartOfThem)
{
  // Sounds that come with the file, and a track that is in no MIDI file.
  const Data tracks = midi::file(0, {track("Piano")});
  const Data other = midi::chunk("MTrk", midi::event(0, {0x90, 60, 100}) + midi::end(48000));
  EXPECT_EQ(TestFile(rmi(riff::chunk("data", tracks) + riff::list("DLS ", other))).summary(), Summary().title("Piano").duration(2500));
  EXPECT_EQ(TestFile(rmi(riff::chunk("data", tracks) + other)).summary(), Summary().title("Piano").duration(2500));
}

TEST(RiffMidi, TracksThatAreCutOffPlayWhatTheyHave)
{
  const Data tracks = midi::file(1, {midi::meta(0, 3, "Title") + midi::event(960, {0x90, 60, 100}), track("Piano")});
  const Data whole = rmi(riff::chunk("data", tracks));
  EXPECT_EQ(TestFile(whole).summary(), Summary().title("Title").duration(2500));
  EXPECT_EQ(TestFile(whole.substr(0, whole.find("Piano"))).summary(), Summary().title("Title").duration(1000));
}

TEST(RiffMidi, WithoutTracksTheFieldsAreRead)
{
  const Data info = riff::info({{"INAM", "Title"}});
  for(const Data &data : {Data(), Data("MThd"), "RIFF" + zeros(100), riff::chunk("data", {}), riff::chunk("data", zeros(100))})
    EXPECT_EQ(TestFile(rmi(info + data)).summary(), Summary().title("Title"));
}
