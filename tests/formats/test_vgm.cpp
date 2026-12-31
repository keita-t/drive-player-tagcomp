// SPDX-License-Identifier: Apache-2.0
//
// VGM files, and what becomes of them when gzip compresses them.
#include <gtest/gtest.h>

#include <random>

#include "support/deflate.h"
#include "support/formats/vgm.h"
#include "support/testfile.h"

using namespace build;
using deflate::Writer;

namespace {

const std::vector<std::string> STRINGS {"Track", "\u66F2", "Game", "\u30B2\u30FC\u30E0", "Console", "\u6A5F\u68B0", "Author", "\u4F5C\u8005", "1991/07/26", "Converter", "Two\nlines"};

Summary summary() { return Summary().title("Track").artist("Author").album("Game").year(1991).duration(10000); }

const Data WHOLE = vgm::file(441000, vgm::gd3(STRINGS));

Data vgz(const Data &compressed) { return deflate::gzip(compressed); }

/// The lengths of codes for all symbols a block can have. Most take 8 bits, and some more than are looked up at once.
deflate::Lengths unevenLengths()
{
  deflate::Lengths lengths(192, 8);
  lengths.resize(222, 9);
  lengths.resize(254, 10);
  lengths.resize(286, 15);
  return lengths;
}

}  // namespace

TEST(Vgm, TheTagSaysEverythingTwice)
{
  const TestFile file(WHOLE);
  EXPECT_EQ(file.media->format(), tagcomp::Format::Vgm);
  EXPECT_EQ(file.summary(), summary());
  const auto &tags = file.media->tags();
  ASSERT_EQ(tags.size(), 11U);
  EXPECT_EQ(tags.values("TITLE"), std::vector<std::string> {"Track"});
  EXPECT_EQ(file.text("ENCODEDBY"), "Converter");
  EXPECT_EQ(file.text("COMMENT"), "Two\nlines");
  std::vector<std::string> native;
  for(const tagcomp::Tag &tag : tags) {
    EXPECT_EQ(tag.form, tagcomp::TagForm::Gd3);
    native.push_back(tag.nativeName + '=' + tag.value);
  }
  EXPECT_EQ(std::count(native.begin(), native.end(), "Track name (original)=\u66F2"), 1);
  EXPECT_EQ(std::count(native.begin(), native.end(), "System name=Console"), 1);
}

TEST(Vgm, TheOriginalNamesAreUsedWhereThereAreNoOthers)
{
  EXPECT_EQ(TestFile(vgm::file(0, vgm::gd3({"", "\u66F2", "", "\u30B2\u30FC\u30E0", "", "", "", "\u4F5C\u8005", "", "", ""}))).summary(),
            Summary().title("\u66F2").artist("\u4F5C\u8005").album("\u30B2\u30FC\u30E0"));
}

TEST(Vgm, TheLogIsNotRead)
{
  const TestFile file(vgm::file(441000, vgm::gd3(STRINGS), 1000000));
  EXPECT_EQ(file.summary(), summary());
  EXPECT_EQ(file.source.reads.size(), 2U);
  EXPECT_FALSE(file.source.hasRead(file.data.size() / 2));
}

TEST(Vgm, ATagThatIsNotThereIsLeftOut)
{
  EXPECT_EQ(TestFile(vgm::file(44100, {})).summary(), Summary().duration(1000));
  EXPECT_EQ(TestFile(vgm::file(44100, zeros(100))).summary(), Summary().duration(1000)) << "no magic";
  EXPECT_EQ(TestFile(WHOLE.substr(0, vgm::HEADER_SIZE)).summary(), Summary().duration(10000)) << "cut off before it";
  EXPECT_FALSE(TestFile(WHOLE.substr(0, 20)));
}

TEST(Vgm, StringsThatAreWholeAreReadOfATagThatIsCutOff)
{
  const Data tag = vgm::gd3({"Track", "", "Game", "", "", "", "Author"});
  EXPECT_EQ(TestFile(vgm::file(0, tag)).summary(), Summary().title("Track").album("Game").artist("Author")) << "fewer than there should be";
  const Data cut = vgm::file(0, tag).substr(0, vgm::HEADER_SIZE + 100 + tag.size() - 3);
  EXPECT_EQ(TestFile(cut).summary(), Summary().title("Track").album("Game"));
  EXPECT_EQ(TestFile(vgz(deflate::stored(cut))).summary(), Summary().title("Track").album("Game"));
}

TEST(Vgm, ATagThatIsTooLargeIsAbsent)
{
  tagcomp::Options options;
  options.maxTagSize = 100;
  const Data large = vgm::file(44100, vgm::gd3({std::string(200, 'x')}));
  EXPECT_EQ(TestFile(large, options).summary(), Summary().duration(1000));
  EXPECT_EQ(TestFile(vgz(deflate::stored(large)), options).summary(), Summary().duration(1000));
}

TEST(Vgz, EveryKindOfBlockIsDecompressed)
{
  const deflate::Items items = deflate::literals(WHOLE);
  EXPECT_EQ(TestFile(vgz(deflate::stored(WHOLE))).summary(), summary());
  EXPECT_EQ(TestFile(vgz(deflate::stored(WHOLE, 50))).summary(), summary());
  EXPECT_EQ(TestFile(vgz(Writer().fixed(items, true).data())).summary(), summary());
  EXPECT_EQ(TestFile(vgz(Writer().dynamic(items, unevenLengths(), {1}, true).data())).summary(), summary());
  EXPECT_EQ(TestFile(vgz(Writer().fixed({items.begin(), items.begin() + 30}).stored(WHOLE.substr(30, 50)).dynamic({items.begin() + 80, items.end()}, unevenLengths(), {0}, true).data())).summary(),
            summary()) << "one of each";
  const auto part = [&items](std::size_t from, std::size_t to) { return deflate::Items(items.begin() + static_cast<std::ptrdiff_t>(from), items.begin() + static_cast<std::ptrdiff_t>(to)); };
  EXPECT_EQ(TestFile(vgz(Writer().fixed(part(0, 70)).fixed(part(70, 140)).dynamic(part(140, 210), unevenLengths(), {1}).fixed(part(210, items.size()), true).data())).summary(),
            summary()) << "codes that were there before";
}

TEST(Vgz, RepetitionsOfEveryLengthAndDistanceAreUndone)
{
  // The log consists of repetitions, so one of a wrong length moves the tag away. The title repeats a text from far back in the log.
  std::mt19937 random(1);
  const Data title = utf16le("0123456789ABCDEF");
  const Data tagStart = "Gd3 " + le32(0x100) + le32(title.size() + 2);
  for(const bool isFixed : {true, false}) {
    SCOPED_TRACE(isFixed);
    Data first;
    for(int i = 0; i < 32768; ++i)
      first += static_cast<char>(random() % 256);
    deflate::Items log = deflate::literals(first);
    std::size_t size = first.size();
    const auto repeat = [&](std::size_t length, std::size_t distance) {
      log.emplace_back(static_cast<unsigned>(length), static_cast<unsigned>(distance));
      size += length;
    };
    for(unsigned length = 3; length <= 258; ++length)
      repeat(length, 1 + random() % 32768);
    for(unsigned distance = 1; distance <= 32768; distance += 1 + distance / 40)
      repeat(3 + random() % 256, distance);
    const deflate::Items text = deflate::literals(title);
    log.insert(log.end(), text.begin(), text.end());
    size += title.size();
    // As far as the title can be from its repetition, which starts behind the first 12 bytes of the tag.
    for(std::size_t left = 32768 - title.size() - tagStart.size(); left > 0;) {
      const std::size_t length = left > 261 ? 258 : left > 258 ? left - 3 : left;
      repeat(length, 1 + random() % 1000 + title.size());
      left -= length;
    }

    Data header = WHOLE.substr(0, vgm::HEADER_SIZE);
    header.replace(0x14, 4, le32(vgm::HEADER_SIZE + size - 0x14));
    deflate::Items all = deflate::literals(header);
    all.insert(all.end(), log.begin(), log.end());
    for(const char c : tagStart)
      all.emplace_back(c);
    all.emplace_back(static_cast<unsigned>(title.size()), 32768U);
    all.insert(all.end(), 2, deflate::Item('\0'));
    Writer out;
    const TestFile file(vgz(isFixed ? out.fixed(all, true).data() : out.dynamic(all, unevenLengths(), deflate::Lengths(30, 5), true).data()));
    EXPECT_EQ(file.summary(), Summary().title("0123456789ABCDEF").duration(10000));
  }
}

TEST(Vgz, TheHeaderOfGzipCanHaveFields)
{
  const Data compressed = deflate::stored(WHOLE);
  const auto name = [](std::size_t length) { return Data(length, 'n') + '\0'; };
  const std::vector<std::pair<unsigned, Data>> headers {
    {0x01, {}}, {0x02, zeros(2)}, {0x04, le16(3) + "abc"}, {0x08, name(9)}, {0x10, name(1000)}, {0x1E, le16(0) + name(0) + name(255) + zeros(2)}, {0x08, name(256)},
  };
  for(const auto &[flags, fields] : headers)
    EXPECT_EQ(TestFile(deflate::gzip(compressed, flags, fields)).summary(), summary()) << flags;
  EXPECT_EQ(TestFile(deflate::gzip(compressed, 0x08, name(100000))).summary(), summary());
  EXPECT_FALSE(TestFile(deflate::gzip({}, 0x08, Data(100, 'n')).substr(0, 50))) << "a name without an end";
  EXPECT_FALSE(TestFile(deflate::gzip({}, 0x04, le16(50000))));
}

TEST(Vgz, AFileCanHaveSeveralMembers)
{
  const auto member = [](const Data &data, unsigned flags = 0, const Data &fields = {}) { return deflate::gzip(deflate::stored(data, 50), flags, fields); };
  for(std::size_t at = 0; at <= WHOLE.size(); at += 7)
    EXPECT_EQ(TestFile(member(WHOLE.substr(0, at)) + member(WHOLE.substr(at), 0x08, Data("name\0", 5))).summary(), summary()) << at;
  EXPECT_EQ(TestFile(member(WHOLE.substr(0, 10)) + member({}) + member(WHOLE.substr(10, 90)) + member(WHOLE.substr(100)) + zeros(500)).summary(), summary());
  EXPECT_EQ(TestFile(member(WHOLE.substr(0, 100)) + "x" + member(WHOLE.substr(100))).summary(), Summary().duration(10000)) << "something between them";
  // Data that are compressed end at any bit, and the header of the next member starts at a whole byte.
  for(std::size_t at = 0; at < 40; ++at) {
    for(const bool isFixed : {true, false}) {
      const deflate::Items items = deflate::literals(WHOLE.substr(0, at));
      Writer first;
      const Data start = isFixed ? first.fixed(items, true).data() : first.dynamic(items, unevenLengths(), {1}, true).data();
      EXPECT_EQ(TestFile(deflate::gzip(start) + member(WHOLE.substr(at), 0x0C, le16(300) + media(300) + "name" + '\0')).summary(), summary()) << at;
    }
  }
  // What a member repeats has to be in it.
  const Data second = deflate::gzip(Writer().fixed({deflate::Item(10, 5)}).stored(WHOLE.substr(110), true).data());
  EXPECT_EQ(TestFile(member(WHOLE.substr(0, 100)) + second).summary(), Summary().duration(10000));
  Data many;
  for(int i = 0; i < 20000; ++i)
    many += member({});
  EXPECT_EQ(TestFile(member(WHOLE.substr(0, 100)) + many + member(WHOLE.substr(100))).summary(), Summary().duration(10000));
}

TEST(Vgz, OtherCompressedFilesAreNotRead)
{
  const Data text = deflate::gzip(deflate::stored(Data(100000, 'x')));
  const TestFile file(text);
  EXPECT_FALSE(file);
  EXPECT_EQ(file.source.reads.size(), 1U);
  for(const Data &data : {text, deflate::gzip({}), deflate::gzip({}).substr(0, 5), deflate::gzip(deflate::stored("Vgm"))}) {
    RecordingSource source(data);
    EXPECT_EQ(tagcomp::detectFormat(source), std::nullopt);
    EXPECT_FALSE(TestFile(data));
  }
}

TEST(Vgz, TheFormatIsKnownFromTheStart)
{
  const Data data = vgz(deflate::stored(vgm::file(441000, vgm::gd3(STRINGS), 60000)));
  RecordingSource source(data);
  EXPECT_EQ(tagcomp::detectFormat(source), tagcomp::Format::Vgm);
  EXPECT_LE(source.bytesRead(), 1100U);
}

TEST(Vgz, LongFieldsOfTheHeaderAreNotReadToKnowTheFormat)
{
  const Data compressed = deflate::stored(WHOLE);
  // Around the end of the first piece that is read, and as long as it can be.
  for(const std::size_t size : {std::size_t {0}, std::size_t {1}, std::size_t {1000}, std::size_t {1011}, std::size_t {1012}, std::size_t {1013}, std::size_t {5000}, std::size_t {65535}}) {
    SCOPED_TRACE(size);
    const Data data = deflate::gzip(compressed, 0x0C, le16(size) + media(size) + "name" + '\0');
    RecordingSource source(data);
    EXPECT_EQ(tagcomp::detectFormat(source), tagcomp::Format::Vgm);
    EXPECT_LE(source.bytesRead(), 3100U);
    EXPECT_EQ(TestFile(data).summary(), summary());
    EXPECT_EQ(TestFile(data, exactReads()).summary(), summary());
  }
}

TEST(Vgz, WhatDoesNotSayItsFormatSoonIsNotReadOn)
{
  Data members;
  for(int i = 0; i < 1000; ++i)
    members += deflate::gzip(deflate::stored({}));
  for(const Data &data : {deflate::gzip({}, 0x08, Data(100000, 'n')), members + vgz(deflate::stored(WHOLE)), deflate::gzip({}, 0x04, le16(50000)) + media(1000)}) {
    RecordingSource source(data);
    EXPECT_EQ(tagcomp::detectFormat(source), std::nullopt);
    EXPECT_LE(source.bytesRead(), 4200U);
  }
}

TEST(Vgz, ALargeFileTakesFewReads)
{
  const TestFile file(vgz(deflate::stored(vgm::file(441000, vgm::gd3(STRINGS), 3000000))));
  EXPECT_EQ(file.summary(), summary());
  EXPECT_LE(file.source.reads.size(), 8U);
}

TEST(Vgz, OnlyWhatComesBeforeTheTagIsRead)
{
  Data whole = vgm::file(441000, vgm::gd3(STRINGS), 0);
  EXPECT_EQ(TestFile(vgz(deflate::stored(whole + media(1000000)))).source.reads.size(), 1U);
}

TEST(Vgz, DamagedDataEndTheFile)
{
  const auto started = [] { return Writer().stored(vgm::file(44100, vgm::gd3(STRINGS)).substr(0, vgm::HEADER_SIZE)); };
  const Summary start = Summary().duration(1000);
  const deflate::Lengths distances(30, 5);
  const std::vector<std::pair<std::string, Data>> endings {
    {"nothing", started().data()},
    {"a kind of block that is none", started().bits(7, 3).data() + media(100)},
    {"a stored block whose size is not the one of its check", started().bits(0, 3).bits(0, 5).data() + le16(100) + le16(100) + media(100)},
    {"a repetition of what was not there", started().fixed({{10, 65}}, true).data()},
    {"a symbol for a length that is none", started().bits(1, 1).bits(1, 2).bits(0x3, 2).bits(0, 3).bits(0x3, 3).data() + media(100)},
    {"more codes than there is room for", started().dynamic({}, deflate::Lengths(257, 1), {1}).data() + media(100)},
    {"more codes for distances than there is room for", started().dynamic({}, unevenLengths(), {1, 1, 1}).data() + media(100)},
    {"no codes at all", started().dynamic({}, deflate::Lengths(257, 0), {0}).data() + media(100)},
    {"a distance without a code", started().dynamic({{10, 1}}, unevenLengths(), {0}).data() + media(100)},
    {"codes that are cut off", started().dynamic({}, unevenLengths(), distances).data().substr(0, 100)},
    {"a repeated length without one before it", started().bits(4, 3).bits(0, 5).bits(0, 5).bits(0, 4).bits(1, 3).bits(0, 9).data() + zeros(100)},
  };
  for(const auto &[what, data] : endings) {
    const TestFile file(vgz(data));
    EXPECT_EQ(file.summary(), start) << what;
    EXPECT_TRUE(file.media && file.media->isComplete()) << what;
  }
}

TEST(Vgz, SmallBlocksDoNotGoOnForever)
{
  const auto with = [&](std::size_t count, std::size_t size) {
    const Data whole = vgm::file(441000, vgm::gd3(STRINGS), count * size);
    Writer out;
    out.stored(whole.substr(0, vgm::HEADER_SIZE));
    for(std::size_t i = 0; i < count; ++i)
      out.stored(whole.substr(vgm::HEADER_SIZE + i * size, size));
    return TestFile(vgz(out.stored(whole.substr(vgm::HEADER_SIZE + count * size), true).data())).summary();
  };
  EXPECT_EQ(with(1000, 0), summary());
  EXPECT_EQ(with(1000, 1), summary());
  EXPECT_EQ(with(20000, 64), summary());
  EXPECT_EQ(with(20000, 0), Summary().duration(10000));
  EXPECT_EQ(with(20000, 63), Summary().duration(10000));
}

TEST(Vgz, ATagThatIsTooFarAwayIsNotLookedFor)
{
  Data whole = WHOLE;
  whole.replace(0x14, 4, le32(200 * 1024 * 1024));
  Writer out;
  out.stored(whole);
  // Each block of this kind takes some 270 bytes and stands for a million.
  const deflate::Items items(4000, deflate::Item(258, 1));
  for(int i = 0; i < 100; ++i)
    out.fixed(items);
  const TestFile file(vgz(out.data()), exactReads());
  EXPECT_EQ(file.summary(), Summary().duration(10000));
  EXPECT_LT(file.source.bytesRead(), 3000U);
}
