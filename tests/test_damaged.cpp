// SPDX-License-Identifier: Apache-2.0
//
// Files that are cut off or damaged. The fuzzer goes further; this is what every build checks.
#include <gtest/gtest.h>

#include <random>
#include <string>
#include <vector>

#include "support/formats/asf.h"
#include "support/formats/matroska.h"
#include "support/formats/midi.h"
#include "support/formats/mp4.h"
#include "support/formats/ogg.h"
#include "support/formats/oma.h"
#include "support/formats/riff.h"
#include "support/promises.h"
#include "support/samples.h"
#include "support/tagforms/id3.h"

using namespace build;

namespace {

const std::vector<std::string> NAMES {
  "sample.mka", "sample.webm", "sample.wav", "sample.avi", "sample.wma", "sample.ogv", "sample.m4a", "sample.mp4", "sample.mov", "sample-keys.mov",
  "sample.3gp", "sample-fragmented.m4a", "sample.caf", "sample.flv", "sample.rm", "sample.mid", "sample.oma", "sample.w64", "sample.rmi", "sample.gym",
  "sample.vgm", "sample.vgz", "sample.tak", "sample.vqf",
};

tagcomp::Options small()
{
  tagcomp::Options options;
  options.readSize = 30;
  options.maxTagSize = 500;
  return options;
}

/// The samples, and files of the formats there is none of.
class Damaged : public testing::TestWithParam<std::string> {
protected:
  Data data()
  {
    if(GetParam() == "sample.mid") {
      return midi::file(1, {midi::meta(0, 3, "Name") + midi::tempo(0, 400000) + midi::tempo(960, 250000) + midi::end(),
                            midi::event(0, {0x90, 60, 100}) + midi::event(1920, {60, 0}) + midi::end(480)});
    }
    if(GetParam() == "sample.oma") {
      id3::TagOptions options;
      options.magic = "ea3";
      const Data frames = id3::text(3, "TIT2", "Title", id3::Utf16) + id3::text(3, "TCON", "(17)") + id3::picture(3, 3, media(300));
      return id3::tag(3, frames, options) + oma::header(oma::Atrac3, oma::parameters(384)) + media(10 * 384);
    }
    return samples::read(GetParam());
  }
};

}  // namespace

TEST_P(Damaged, ACutOffFileKeepsThePromises)
{
  const Data whole = data();
  for(std::size_t size = 0; size < whole.size(); size += 1 + whole.size() / 1500)
    ASSERT_EQ(promises::broken(std::string_view(whole).substr(0, size), size % 2 ? small() : tagcomp::Options()), "") << size;
}

TEST_P(Damaged, AFileWithWrongBytesKeepsThePromises)
{
  const Data whole = data();
  std::mt19937 random(1);  // The same files in every run.
  for(int i = 0; i < 1500; ++i) {
    Data damaged = whole;
    // Most of what decides is at the beginning.
    const std::size_t range = i % 2 ? damaged.size() : std::min<std::size_t>(damaged.size(), 1500);
    for(unsigned changes = random() % 8 + 1; changes > 0; --changes) {
      constexpr unsigned char VALUES[] = {0x00, 0x01, 0x7F, 0x80, 0xFF};
      const auto value = random();
      damaged[random() % range] = static_cast<char>(value % 2 ? VALUES[value / 2 % 5] : value >> 8 & 0xFF);
    }
    ASSERT_EQ(promises::broken(damaged, i % 3 ? small() : tagcomp::Options()), "") << i;
  }
}

TEST_P(Damaged, ASourceThatGivesUpIsLeftAlone)
{
  const Data whole = data();
  for(std::size_t reads = 0; reads < 60; ++reads)
    ASSERT_EQ(promises::broken(whole, small(), reads), "") << reads;
}

TEST(Hostile, AFileFullOfTagsGivesNoMoreThanAProgramCanUse)
{
  ogg::Fields fields;
  for(int i = 0; i < 60000; ++i)
    fields.emplace_back(i % 2 ? "ALBUM ARTIST" : "ALBUMARTIST", "x");
  const auto pageOf = [](std::uint32_t sequence, const Data &packet, bool begins, bool continued, bool unfinished) {
    ogg::PageOptions options;
    options.beginsStream = begins;
    options.continued = continued;
    options.unfinished = unfinished;
    return ogg::page(1, sequence, 0, {packet}, options);
  };
  Data comment = ogg::vorbisComment(fields);
  comment.resize(comment.size() / 255 * 255 + 1);
  Data ogg = pageOf(0, ogg::vorbisHeader(), true, false, false);
  std::uint32_t sequence = 1;
  constexpr std::size_t PAGE = 255 * 255;
  for(std::size_t i = 0; i < comment.size(); i += PAGE, ++sequence)
    ogg += pageOf(sequence, comment.substr(i, PAGE), false, i > 0, i + PAGE < comment.size());

  Data info;
  for(int i = 0; i < 100000; ++i) {
    Data name(4, ' ');
    for(int j = 0, rest = i; j < 4; ++j, rest /= 90)
      name[static_cast<std::size_t>(j)] = static_cast<char>('!' + rest % 90);
    info += name + le32(2) + "x" + '\0';
  }
  const Data list = "INFO" + info;
  const Data wav = riff::wav(riff::fmt() + "LIST" + le32(list.size()) + list);

  Data strings = byte(3);
  for(int i = 0; i < 500000; ++i)
    strings += Data("x\0", 2);
  const Data frames = id3::frame(3, "TPE1", strings) + id3::frame(3, "TPE2", strings) + id3::frame(3, "TCOM", strings);
  const Data id3 = riff::wav(riff::fmt() + riff::chunk("id3 ", id3::tag(3, frames)));

  for(const Data &data : {ogg, wav, id3}) {
    EXPECT_EQ(promises::broken(data), "");
    tagcomp::MemorySource source(data.data(), data.size());
    const auto file = tagcomp::MediaFile::open(source);
    ASSERT_TRUE(file);
    EXPECT_GT(file->tags().size(), 5000U);
    EXPECT_LE(file->tags().size(), 10000U);
  }
}

TEST(Hostile, ANameThatIsSharedIsNotCopiedWithoutEnd)
{
  // A name of 20 kB for each of many values of one letter.
  const std::string name(20000, 'n');
  Data strings = byte(id3::Utf8) + name + '\0';
  Data values;
  for(int i = 0; i < 60; ++i) {
    strings += Data("x\0", 2);
    values += mp4::data(1, "x");
  }
  const Data id3 = riff::wav(riff::fmt() + riff::chunk("id3 ", id3::tag(4, id3::frame(4, "TXXX", strings) + id3::frame(4, "TXXX", strings) + id3::text(4, "TIT2", "Title"))));
  Data freeForm;
  Data named;
  for(int i = 0; i < 100; ++i) {
    freeForm += mp4::box("----", mp4::fullBox("mean", "com.apple.iTunes") + mp4::fullBox("name", name) + values);
    named += mp4::box(be32(1), values);
  }
  const Data itunes = mp4::ftyp() + mp4::moov(mp4::udta(mp4::itunes(freeForm + mp4::item("\251nam", "Title"))));
  const Data keys = mp4::fullBox("keys", be32(2) + be32(8 + name.size()) + "mdta" + name + be32(8 + 5) + "mdta" + "title");
  const Data quickTime = mp4::ftyp() + mp4::moov(mp4::box("meta", mp4::handler("mdta") + keys + mp4::box("ilst", named + mp4::box(be32(2), mp4::data(1, "Title")))));

  for(const Data &data : {id3, itunes, quickTime}) {
    EXPECT_EQ(promises::broken(data), "");
    tagcomp::MemorySource source(data.data(), data.size());
    const auto file = tagcomp::MediaFile::open(source);
    ASSERT_TRUE(file);
    std::size_t size = 0;
    for(const tagcomp::Tag &tag : file->tags())
      size += tag.name.size() + tag.nativeName.size();
    EXPECT_GT(file->tags().size(), 20U);
    EXPECT_LE(size, 1024U * 1024);
    EXPECT_EQ(file->tags().text("TITLE"), "Title") << "there is room for a name of a usual size behind them";
  }
}

TEST(Hostile, AFileFullOfTextIsNotReadWhole)
{
  tagcomp::Options options;
  options.readSize = 100;
  options.maxTagSize = 1000;
  Data items;
  for(int i = 0; i < 200; ++i)
    items += mp4::item("\251cmt", std::string(900, 'x'));
  const Data data = mp4::ftyp() + mp4::moov(mp4::udta(mp4::itunes(items)));
  EXPECT_EQ(promises::broken(data, options), "");
  promises::StrictSource source(data, 1000000);
  const auto file = tagcomp::MediaFile::open(source, options);
  ASSERT_TRUE(file);
  EXPECT_EQ(file->tags().size(), 17U);
  EXPECT_TRUE(file->isComplete()) << "the source is not to blame";
}

INSTANTIATE_TEST_SUITE_P(Samples, Damaged, testing::ValuesIn(NAMES), [](const auto &test) {
  std::string name = test.param;
  for(char &c : name) {
    if(c == '.' || c == '-')
      c = '_';
  }
  return name;
});
