// SPDX-License-Identifier: LGPL-2.1-only
//
// Files that are cut off or damaged. The fuzzer goes further; this is what every build checks.
#include <gtest/gtest.h>

#include <random>
#include <string>
#include <vector>

#include "support/asf.h"
#include "support/id3.h"
#include "support/matroska.h"
#include "support/mp4.h"
#include "support/ogg.h"
#include "support/others.h"
#include "support/promises.h"
#include "support/riff.h"
#include "support/samples.h"

using namespace build;

namespace {

const std::vector<std::string> NAMES {
  "sample.mka", "sample.webm", "sample.wav", "sample.avi", "sample.wma", "sample.ogv", "sample.m4a", "sample.mp4", "sample.mov", "sample-keys.mov",
  "sample.3gp", "sample-fragmented.m4a", "sample.caf", "sample.flv", "sample.rm", "sample.mid", "sample.oma",
};

tagcomp::Options small()
{
  tagcomp::Options options;
  options.readSize = 30;
  options.maxTextSize = 500;
  return options;
}

/// The samples of FFmpeg, and files of the formats it does not write.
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

INSTANTIATE_TEST_SUITE_P(Samples, Damaged, testing::ValuesIn(NAMES), [](const auto &test) {
  std::string name = test.param;
  for(char &c : name) {
    if(c == '.' || c == '-')
      c = '_';
  }
  return name;
});
