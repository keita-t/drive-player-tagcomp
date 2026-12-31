// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include "support/formats/flv.h"
#include "support/testfile.h"

using namespace build;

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
