// SPDX-License-Identifier: Apache-2.0
#include "tagforms/apev2.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/names.h"
#include "core/text.h"

namespace tagcomp::apev2 {

namespace {

constexpr std::string_view MAGIC = "APETAGEX";

// The magic, the version, the size, the number of items, flags and 8 reserved bytes. The size counts the items and this footer. A tag can
// start with a header that looks the same but for a flag; nothing in it is needed.
constexpr std::uint64_t FOOTER_SIZE = 32;
constexpr std::uint32_t IS_HEADER = 0x20000000;
// Version 1 did not tell the encoding of its text.
constexpr std::uint32_t VERSION_2 = 2000;

constexpr std::uint64_t ID3V1_SIZE = 128;

// How much of the end of the file is read at once. Most tags fit into it, so that the items come with the footer.
constexpr std::uint64_t END_SIZE = 4096;

// The size of the value and the flags of an item, before its key. That has up to 255 characters and a zero behind them.
constexpr std::uint64_t ITEM_HEADER_SIZE = 8;
constexpr std::size_t MAX_KEY_LENGTH = 255;

// Items looked at. Real tags have a few dozen.
constexpr std::uint32_t MAX_ITEMS = 4096;

// How much of a picture is read to find where its image starts.
constexpr std::uint64_t PICTURE_PREFIX_SIZE = 4096;

/// What an item is, by two bits of its flags. A link leads to something outside of the file and is text as well.
enum class ItemType { Text = 0, Binary = 1, Link = 2 };

/// The keys of pictures, in the order of the types of ID3v2.
constexpr std::string_view PICTURES[] = {
  "Other", "Png Icon", "Icon", "Front", "Back", "Leaflet", "Media",
  "Lead Artist", "Artist", "Conductor", "Band", "Composer", "Lyricist", "Recording Location",
  "During Recording", "During Performance", "Video Capture", "Fish", "Illustration", "Band Logotype", "Publisher Logotype",
};

/// The type of the picture under \p key, which reads "Cover Art (Front)", or nothing if that is no key of one.
std::optional<PictureType> pictureTypeOf(std::string_view key)
{
  constexpr std::string_view START = "Cover Art (";
  if(key.size() <= START.size() || !equalsIgnoringCase(key.substr(0, START.size()), START) || key.back() != ')')
    return std::nullopt;
  const std::string_view name = key.substr(START.size(), key.size() - START.size() - 1);
  const auto *const found = std::find_if(std::begin(PICTURES), std::end(PICTURES), [name](std::string_view picture) { return equalsIgnoringCase(picture, name); });
  return found == std::end(PICTURES) ? PictureType::Other : pictureType(static_cast<std::uint32_t>(found - std::begin(PICTURES)));
}

/// The media type of an image by the end of its file name, which is all a tag says about that.
std::string typeOfFile(std::string_view name)
{
  const std::size_t dot = name.rfind('.');
  const std::string_view extension = dot == std::string_view::npos ? std::string_view() : name.substr(dot + 1);
  for(const std::string_view known : {"jpg", "jpeg", "png", "gif", "bmp", "webp"}) {
    if(equalsIgnoringCase(extension, known))
      return imageType(known);
  }
  return {};
}

/// The items of a tag: where they start, where they end, and how many there should be.
struct Items {
  std::uint64_t start = 0;
  std::uint64_t end = 0;
  std::uint32_t count = 0;
  bool isUtf8 = true;
};

/// The items of the tag that ends at \p end of \p bytes, which start at \p offset of the file.
std::optional<Items> itemsBefore(ByteView bytes, std::uint64_t offset, std::size_t end)
{
  if(end < FOOTER_SIZE)
    return std::nullopt;
  const ByteView footer = bytes.sub(end - FOOTER_SIZE, FOOTER_SIZE);
  const std::uint64_t size = footer.le32(12);
  if(!footer.contains(MAGIC) || footer.le32(20) & IS_HEADER || size < FOOTER_SIZE || size > offset + end)
    return std::nullopt;
  return Items {offset + end - size, offset + end - FOOTER_SIZE, footer.le32(16), footer.le32(8) >= VERSION_2};
}

void readPicture(Reader &in, PictureType type, std::uint64_t offset, std::uint64_t size, std::deque<Picture> &pictures)
{
  // The name of a file, a zero and the image.
  const auto bytes = in.read(offset, static_cast<std::size_t>(std::min(size, PICTURE_PREFIX_SIZE)));
  if(!bytes)
    return;
  const ByteView name = untilNul(*bytes);
  if(name.size() + 1 >= size || name.size() == bytes->size())
    return;
  Picture picture;
  picture.type = type;
  picture.fileName = trimmed(fromUtf8(name));
  picture.mimeType = typeOfFile(picture.fileName);
  pictures.push_back(PictureAccess::at(std::move(picture), offset + name.size() + 1, size - name.size() - 1));
}

void readText(TagBlock &block, const std::string &key, ByteView value, bool isUtf8)
{
  // foobar2000 and TagLib have a name of their own for one of the keys.
  const KnownName known = equalsIgnoringCase(key, "MixArtist") ? KnownName {"REMIXER"} : freeFormName(key);
  // Several values have a zero between them.
  for(std::size_t start = 0; start < value.size();) {
    const std::size_t end = endOfString(value, start, 1);
    const ByteView text = value.sub(start, end - start);
    block.add(known, key, isUtf8 ? fromUtf8(text) : fromUtf8OrLatin1(text));
    start = end + 1;
  }
}

void readItems(Reader &in, const Items &items, TagBlock &block, std::deque<Picture> &pictures)
{
  std::uint64_t position = items.start;
  for(std::uint32_t i = 0; i < std::min(items.count, MAX_ITEMS) && items.end - position > ITEM_HEADER_SIZE; ++i) {
    const auto header = in.read(position, static_cast<std::size_t>(std::min<std::uint64_t>(items.end - position, ITEM_HEADER_SIZE + MAX_KEY_LENGTH + 1)));
    if(!header)
      return;
    const ByteView bytes(*header);
    const std::uint64_t size = bytes.le32(0);
    const auto type = static_cast<ItemType>(bytes.le32(4) >> 1 & 3);
    const ByteView name = untilNul(bytes.sub(ITEM_HEADER_SIZE));
    const bool isKey = std::all_of(name.begin(), name.end(), [](std::uint8_t c) { return c >= 0x20 && c <= 0x7E; });
    position += ITEM_HEADER_SIZE + name.size() + 1;
    if(name.empty() || name.size() > MAX_KEY_LENGTH || !isKey || position > items.end || size > items.end - position)
      return;
    const std::string key(name.chars());
    if(type == ItemType::Text || type == ItemType::Link) {
      if(const auto value = in.readText(position, size))
        readText(block, key, *value, items.isUtf8);
    }
    else if(const auto picture = pictureTypeOf(key); picture && type == ItemType::Binary) {
      readPicture(in, *picture, position, size, pictures);
    }
    position += size;
  }
}

}  // namespace

void readAtEnd(Reader &in, TagBlock &block, std::deque<Picture> &pictures)
{
  const auto size = static_cast<std::size_t>(std::min(in.size(), END_SIZE));
  const std::uint64_t offset = in.size() - size;
  const auto end = in.read(offset, size);
  if(!end)
    return;
  const ByteView bytes(*end);
  auto items = itemsBefore(bytes, offset, size);
  if(!items && size >= ID3V1_SIZE && bytes.contains("TAG", size - ID3V1_SIZE))
    items = itemsBefore(bytes, offset, size - ID3V1_SIZE);
  if(items)
    readItems(in, *items, block, pictures);
}

}  // namespace tagcomp::apev2
