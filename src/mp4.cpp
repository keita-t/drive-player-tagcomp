// SPDX-License-Identifier: LGPL-2.1-only
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "formatreader.h"
#include "id3v2.h"
#include "text.h"

namespace tagcomp {

namespace {

/// The type of a box as a number, from the four characters it is known by.
constexpr std::uint32_t type(const char (&text)[5])
{
  std::uint32_t value = 0;
  for(std::size_t i = 0; i < 4; ++i)
    value = value << 8 | static_cast<unsigned char>(text[i]);
  return value;
}

// Boxes looked at in one list; a file's lists hold a few dozen at most.
constexpr std::size_t MAX_BOXES = 64;
// Items looked at in an item list. Some taggers write a hundred.
constexpr std::size_t MAX_ITEMS = 256;

/// A box in the file. One that says it is larger than what it is in, as in a file that was cut short, ends with that.
struct Box {
  std::uint32_t type = 0;
  std::uint64_t dataStart = 0;
  std::uint64_t end = 0;

  std::uint64_t dataSize() const { return end - dataStart; }
};

/// A box inside one that was read whole.
struct Child {
  std::uint32_t type = 0;
  ByteView data;
};

std::vector<Child> childrenOf(ByteView data)
{
  std::vector<Child> children;
  while(data.has(0, 8) && children.size() < MAX_BOXES) {
    const std::uint32_t size = data.be32(0);
    if(size < 8 || size > data.size())
      break;
    children.push_back({data.be32(4), data.sub(8, size - 8)});
    data = data.sub(size);
  }
  return children;
}

/// The types a \c data box states for its value.
enum DataType : std::uint32_t {
  Unspecified = 0,
  Utf8 = 1,
  Utf16 = 2,
  Utf8ForSorting = 4,
  Utf16ForSorting = 5,
  Gif = 12,
  Jpeg = 13,
  Png = 14,
  Signed = 21,
  Unsigned = 22,
  Bmp = 27,
  Signed8 = 65,
  Signed16 = 66,
  Signed32 = 67,
  Signed64 = 74,
  Unsigned8 = 75,
  Unsigned16 = 76,
  Unsigned32 = 77,
  Unsigned64 = 78,
};

/// The number that \p bytes, which are 1 to 8, hold, in digits.
std::string numberIn(ByteView bytes, bool isSigned)
{
  if(bytes.empty() || bytes.size() > 8)
    return {};
  const std::uint64_t value = bytes.be(0, bytes.size());
  if(!isSigned)
    return std::to_string(value);
  const std::size_t unused = 64 - 8 * bytes.size();
  return std::to_string(static_cast<std::int64_t>(value << unused) >> unused);
}

struct CodedBox {
  std::uint32_t type;
  std::string_view name;
  int preference = 0;
};

// The names of the items iTunes defines and of QuickTime's user data, which share the ones that start with the
// copyright sign.
constexpr CodedBox TEXTS[] = {
  {type("\251nam"), "TITLE"},
  {type("\251ART"), "ARTIST"},
  {type("\251aut"), "ARTIST", 1},
  {type("\251alb"), "ALBUM"},
  {type("aART"), "ALBUMARTIST"},
  {type("\251gen"), "GENRE"},
  {type("\251day"), "DATE"},
  {type("\251wrt"), "COMPOSER"},
  {type("\251com"), "COMPOSER", 1},
  {type("\251cmt"), "COMMENT"},
  {type("\251cpy"), "COPYRIGHT"},
  {type("cprt"), "COPYRIGHT", 1},
  {type("desc"), "DESCRIPTION"},
  {type("\251des"), "DESCRIPTION", 1},
  {type("ldes"), "DESCRIPTION", 2},
  {type("\251lyr"), "LYRICS"},
  {type("\251grp"), "GROUPING"},
  {type("\251too"), "ENCODING"},
  {type("\251swr"), "ENCODING", 1},
  {type("\251enc"), "ENCODEDBY"},
  {type("\251con"), "CONDUCTOR"},
  {type("\251pub"), "LABEL"},
  {type("tmpo"), "BPM"},
  {type("cpil"), "COMPILATION"},
  {type("sonm"), "TITLESORT"},
  {type("soar"), "ARTISTSORT"},
  {type("soal"), "ALBUMSORT"},
  {type("soaa"), "ALBUMARTISTSORT"},
  {type("soco"), "COMPOSERSORT"},
};

constexpr CodedBox ASSETS[] = {
  {type("titl"), "TITLE"},
  {type("perf"), "ARTIST"},
  {type("auth"), "ARTIST", 1},
  {type("albm"), "ALBUM"},
  {type("gnre"), "GENRE"},
  {type("yrrc"), "DATE"},
  {type("dscp"), "DESCRIPTION"},
  {type("cprt"), "COPYRIGHT"},
};

template <std::size_t N>
const CodedBox *findBox(const CodedBox (&table)[N], std::uint32_t type)
{
  const auto found = std::find_if(std::begin(table), std::end(table), [type](const CodedBox &entry) { return entry.type == type; });
  return found == std::end(table) ? nullptr : found;
}

/// The four characters of \p type.
std::string nativeName(std::uint32_t type)
{
  const std::uint8_t bytes[] = {static_cast<std::uint8_t>(type >> 24), static_cast<std::uint8_t>(type >> 16),
                                static_cast<std::uint8_t>(type >> 8), static_cast<std::uint8_t>(type)};
  return fromLatin1(ByteView(bytes, 4));
}

/// The three letters of an ISO 639-2/T code, which are packed into 5 bits each, or an empty string for "und" and for
/// what is no such code.
std::string languageOf(std::uint16_t packed)
{
  std::string code;
  for(const int shift : {10, 5, 0}) {
    const int letter = packed >> shift & 0x1F;
    if(letter < 1 || letter > 26)
      return {};
    code += static_cast<char>('a' + letter - 1);
  }
  return code == "und" ? std::string() : code;
}

/// Decodes a user data string, whose language code says what its encoding is: Unicode for an ISO 639-2/T code, which is
/// 0x400 or more, and the script of the language on a classic Mac for a smaller one or for 0x7FFF, an unspecified language.
///
/// Writers do not keep to that. A byte-order mark starts UTF-16 under either kind of code, and many leave the default
/// code 0, English, over text in UTF-8. The rest is Mac Roman for the languages written in it. Text in any other script of the Mac is left
/// out, because no text is better than misread text.
std::string userText(ByteView bytes, std::uint16_t language)
{
  if(bytes.be16(0) == 0xFEFF)
    return fromUtf16Be(bytes.sub(2));
  bytes = untilNul(bytes);
  if(isUtf8(bytes))
    return std::string(bytes.chars());
  constexpr std::uint16_t UNSPECIFIED = 0x7FFF;
  // English, French, German, Italian, Dutch, Swedish, Spanish, Danish, Portuguese and Norwegian are 0 to 9, Finnish is 13.
  return language <= 9 || language == 13 || language == UNSPECIFIED ? fromMacRoman(bytes) : std::string();
}

/// MP4, QuickTime and 3GPP.
///
/// A file is a list of boxes, one of which holds the media and is skipped, and one, the movie box, everything that is read
/// here. The boxes of the tracks, most of the movie box of a long video, are skipped as well.
///
/// Writers keep tags in five forms, which are read in this order of precedence:
///   1. an iTunes item list, by taggers and iTunes: a \c meta box with an \c ilst box in the user data
///   2. QuickTime metadata, by Apple's devices: the same, with a \c keys box that names the items
///   3. QuickTime user data, by QuickTime 7 and FFmpeg: strings directly in the user data
///   4. 3GPP asset information, by phones: boxes directly in the user data
///   5. an ID3v2 tag in an \c ID32 box
class Mp4Reader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    // The walk ends at the movie box: what follows it can be thousands of fragments.
    std::optional<Box> movie;
    bool hasMedia = false;
    std::uint64_t position = 0;
    for(std::size_t i = 0; i < MAX_BOXES && !movie; ++i) {
      const auto box = boxAt(position, in_.size());
      if(!box)
        return false;
      if(box->type == type("moov"))
        movie = box;
      hasMedia = hasMedia || box->type == type("mdat");
      position = box->end;
    }
    if(!movie)
      return false;
    const auto children = boxesIn(movie->dataStart, movie->end);
    // There should be one of each, but some tools add a second one instead of changing the one that is there.
    for(const Box &child : children) {
      if(child.type == type("udta"))
        readUserData(child);
    }
    for(const Box &child : children) {
      if(child.type == type("meta"))
        readMetadata(child);
    }
    readLength(children, movie->end, hasMedia);
    return true;
  }

  std::optional<Picture> nextPicture() override
  {
    // Where the images are is only looked up now: a file can have several, each with a header behind the one before.
    for(const Box &item : std::exchange(covers_, {}))
      readCovers(item);
    return FormatReader::nextPicture();
  }

private:
  enum Block { ItunesItemsBlock, QuickTimeMetadataBlock, UserDataBlock, AssetsBlock, Id3Block };

  /// The box at \p position in something that ends at \p end, or nothing if there is none.
  std::optional<Box> boxAt(std::uint64_t position, std::uint64_t end)
  {
    if(position >= end || end - position < 8)
      return std::nullopt;
    const auto header = in_.read(position, 8);
    if(!header)
      return std::nullopt;
    std::uint64_t headerSize = 8;
    std::uint64_t size = ByteView(*header).be32(0);
    if(size == 1) {
      // The size of a box larger than 4 GiB follows the type.
      const auto longSize = in_.read(position + 8, 8);
      if(!longSize)
        return std::nullopt;
      headerSize = 16;
      size = ByteView(*longSize).be64(0);
    }
    else if(size == 0) {
      // The last box, up to the end of what it is in.
      size = end - position;
    }
    if(size < headerSize || end - position < headerSize)
      return std::nullopt;
    return Box {ByteView(*header).be32(4), position + headerSize, std::min(saturatingAdd(position, size), end)};
  }

  /// The boxes from \p start to \p end, no more than \p count. The walk stops where no box is and after one that reaches \p end.
  std::vector<Box> boxesIn(std::uint64_t start, std::uint64_t end, std::size_t count = MAX_BOXES)
  {
    std::vector<Box> boxes;
    std::uint64_t position = start;
    while(boxes.size() < count) {
      const auto box = boxAt(position, end);
      if(!box)
        break;
      boxes.push_back(*box);
      position = box->end;
    }
    return boxes;
  }

  static const Box *find(const std::vector<Box> &boxes, std::uint32_t type)
  {
    const auto found = std::find_if(boxes.begin(), boxes.end(), [type](const Box &box) { return box.type == type; });
    return found == boxes.end() ? nullptr : &*found;
  }

  std::optional<Bytes> dataOf(const Box &box) { return in_.readText(box.dataStart, box.dataSize()); }

  void readUserData(const Box &userData)
  {
    for(const Box &box : boxesIn(userData.dataStart, userData.end)) {
      if(box.type == type("meta")) {
        readMetadata(box);
        continue;
      }
      const CodedBox *asset = findBox(ASSETS, box.type);
      const bool isText = box.type >> 24 == 0xA9;
      if(!asset && !isText)
        continue;
      const auto data = dataOf(box);
      if(!data)
        continue;
      if(isText)
        readUserText(box.type, *data);
      else
        readAsset(*asset, *data);
    }
  }

  /// A \c meta box. In the ISO format it has a version and flags before its children, in QuickTime it has not, which the
  /// handler box that comes first tells apart.
  void readMetadata(const Box &metadata)
  {
    const auto start = in_.read(metadata.dataStart, 8);
    if(!start || metadata.dataSize() < 8)
      return;
    const bool isQuickTime = ByteView(*start).be32(4) == type("hdlr");
    const auto children = boxesIn(metadata.dataStart + (isQuickTime ? 0 : 4), metadata.end);
    if(const Box *id3 = find(children, type("ID32"))) {
      // A version, flags and a language, and then the tag.
      constexpr std::uint64_t FIELDS_SIZE = 6;
      if(id3->dataSize() > FIELDS_SIZE) {
        TagBlock block(tags_, TagForm::Id3v2, Id3Block);
        id3v2::read(in_, id3->dataStart + FIELDS_SIZE, id3->dataSize() - FIELDS_SIZE, block, pictures_);
      }
    }
    const Box *items = find(children, type("ilst"));
    if(!items)
      return;
    if(const Box *keys = find(children, type("keys"))) {
      if(const auto names = dataOf(*keys))
        readNamedItems(*items, keyNames(*names));
    }
    else {
      readItunesItems(*items);
    }
  }

  /// The names in a \c keys box: a version and flags, a count, and for each name its size, a namespace and the name.
  static std::vector<std::string> keyNames(ByteView data)
  {
    std::vector<std::string> names;
    const std::uint32_t count = data.be32(4);
    std::size_t position = 8;
    while(names.size() < std::min<std::size_t>(count, MAX_ITEMS) && data.has(position, 8)) {
      const std::size_t size = data.be32(position);
      if(size < 8 || !data.has(position, size))
        break;
      names.push_back(fromUtf8(data.sub(position + 8, size - 8)));
      position += size;
    }
    return names;
  }

  /// What a name in a \c keys box means.
  static KnownName meaningOf(std::string_view name)
  {
    constexpr std::string_view NAMESPACE = "com.apple.quicktime.";
    const bool isApples = name.substr(0, NAMESPACE.size()) == NAMESPACE;
    KnownName known = freeFormName(isApples ? name.substr(NAMESPACE.size()) : name);
    // Apple's devices say by this when a video was recorded, which is the date of the work and not only of the file.
    if(isApples && known.name == "CREATIONTIME")
      known = {"DATE", 3};
    return known;
  }

  void readNamedItems(const Box &items, const std::vector<std::string> &names)
  {
    // Any number of items can have the same name.
    std::vector<KnownName> meanings;
    for(const std::string &name : names)
      meanings.push_back(meaningOf(name));
    TagBlock block(tags_, TagForm::QuickTimeMetadata, QuickTimeMetadataBlock);
    for(const Box &item : boxesIn(items.dataStart, items.end, MAX_ITEMS)) {
      // The type of an item is the number of its name, counted from one.
      if(item.type < 1 || item.type > names.size())
        continue;
      const auto data = dataOf(item);
      if(!data)
        continue;
      for(const Child &value : childrenOf(*data))
        block.add(meanings[item.type - 1], names[item.type - 1], textOf(value));
    }
  }

  void readItunesItems(const Box &items)
  {
    TagBlock block(tags_, TagForm::ItunesItems, ItunesItemsBlock);
    for(const Box &item : boxesIn(items.dataStart, items.end, MAX_ITEMS)) {
      if(item.type == type("covr")) {
        covers_.push_back(item);
        continue;
      }
      const auto data = dataOf(item);
      if(!data)
        continue;
      const std::string native = nativeName(item.type);
      if(item.type == type("----"))
        readFreeFormItem(block, native, *data);
      else if(item.type == type("trkn") || item.type == type("disk"))
        readPosition(block, item.type == type("trkn") ? "TRACKNUMBER" : "DISCNUMBER", native, *data);
      else if(item.type == type("gnre"))
        readGenreNumber(block, native, *data);
      else {
        const CodedBox *text = findBox(TEXTS, item.type);
        for(const Child &value : childrenOf(*data))
          block.add(text ? KnownName {std::string(text->name), text->preference} : KnownName {}, native, textOf(value, item.type));
      }
    }
  }

  /// The value in a \c data box as text: a type, a locale and the value, which can also be a number. Some writers do not state the
  /// type; \p owner is the type of the item, which says in that case what the value is.
  static std::string textOf(const Child &box, std::uint32_t owner = 0)
  {
    if(box.type != type("data") || box.data.size() <= 8)
      return {};
    const ByteView value = box.data.sub(8);
    switch(box.data.be32(0) & 0xFFFFFF) {
    case Utf8:
    case Utf8ForSorting: return fromUtf8OrLatin1(value);
    case Utf16:
    case Utf16ForSorting: return fromUtf16WithMark(value);
    case Signed:
    case Signed8:
    case Signed16:
    case Signed32:
    case Signed64: return numberIn(value, true);
    case Unsigned:
    case Unsigned8:
    case Unsigned16:
    case Unsigned32:
    case Unsigned64: return numberIn(value, false);
    case Unspecified:
      if(owner == type("tmpo") || owner == type("cpil"))
        return numberIn(value, true);
      return findBox(TEXTS, owner) ? fromUtf8OrLatin1(value) : std::string();
    default: return {};
    }
  }

  /// Two padding bytes, the number of the track or disc and how many there are.
  static void readPosition(TagBlock &block, std::string_view name, const std::string &native, ByteView item)
  {
    for(const Child &value : childrenOf(item)) {
      const unsigned number = value.data.be16(8 + 2);
      const unsigned total = value.data.be16(8 + 4);
      if(value.type == type("data") && number > 0)
        block.add(name, native, std::to_string(number) + (total > 0 ? '/' + std::to_string(total) : std::string()));
    }
  }

  /// The number of a genre in the list of ID3v1, plus one. Some writers put the name there.
  static void readGenreNumber(TagBlock &block, const std::string &native, ByteView item)
  {
    for(const Child &value : childrenOf(item)) {
      const KnownName genre {"GENRE", 1};
      const ByteView number = value.data.sub(8);
      if((value.data.be32(0) & 0xFFFFFF) == Utf8)
        block.add(genre, native, textOf(value));
      else if(value.type == type("data") && !number.empty() && number.size() <= 8 && number.be(0, number.size()) > 0)
        block.add(genre, native, id3v1Genre(static_cast<std::size_t>(number.be(0, number.size()) - 1)));
    }
  }

  /// An item whose name was chosen by its writer: the domain of that, the name and the values.
  static void readFreeFormItem(TagBlock &block, const std::string &native, ByteView item)
  {
    std::string domain;
    std::string name;
    std::string fullName;
    KnownName known;
    for(const Child &part : childrenOf(item)) {
      // Both have a version and flags before the text.
      if(part.type == type("mean")) {
        domain = fromUtf8(part.data.sub(4));
        fullName.clear();
      }
      else if(part.type == type("name")) {
        name = fromUtf8(part.data.sub(4));
        fullName.clear();
      }
      else {
        if(fullName.empty()) {
          fullName = native + ':' + domain + ':' + name;
          known = freeFormName(name);
          known.preference += 10;
        }
        block.add(known, fullName, textOf(part));
      }
    }
  }

  /// The images of a \c covr item, each in a \c data box. Only the headers of these are read.
  void readCovers(const Box &item)
  {
    for(const Box &box : boxesIn(item.dataStart, item.end)) {
      if(box.type != type("data") || box.dataSize() <= 8)
        continue;
      const auto header = in_.read(box.dataStart, 8);
      if(!header)
        return;
      Picture picture;
      picture.type = PictureType::FrontCover;
      switch(ByteView(*header).be32(0) & 0xFFFFFF) {
      case Gif: picture.mimeType = "image/gif"; break;
      case Jpeg: picture.mimeType = "image/jpeg"; break;
      case Png: picture.mimeType = "image/png"; break;
      case Bmp: picture.mimeType = "image/bmp"; break;
      default: break;
      }
      pictures_.push_back(PictureAccess::at(std::move(picture), box.dataStart + 8, box.dataSize() - 8));
    }
  }

  /// A user data string: a size, a language and the text. QuickTime's specification counts all of it in the size, writers, FFmpeg among
  /// them, only the text. Some have put the \c data box of an item list there instead.
  void readUserText(std::uint32_t boxType, ByteView data)
  {
    const CodedBox *text = findBox(TEXTS, boxType);
    const KnownName known = text ? KnownName {std::string(text->name), text->preference} : KnownName {};
    TagBlock block(tags_, TagForm::QuickTimeUserData, UserDataBlock);
    // Text can start with these letters as well. It is as long as they are at least, and a box with that for the start of its size would
    // be far larger than the one it is in.
    const bool isText = data.be16(0) >= 4 && data.be32(0) > data.size();
    if(data.be32(4) == type("data") && !isText) {
      for(const Child &value : childrenOf(data))
        block.add(known, nativeName(boxType), textOf(value, boxType));
      return;
    }
    if(!data.has(0, 4))
      return;
    const std::size_t stated = data.be16(0);
    const std::uint16_t language = data.be16(2);
    if(data.has(4, stated))
      block.add(known, nativeName(boxType), userText(data.sub(4, stated), language), language >= 0x400 ? languageOf(language) : std::string());
    else if(stated >= 4 && data.has(0, stated))
      block.add(known, nativeName(boxType), userText(data.sub(4, stated - 4), language), language >= 0x400 ? languageOf(language) : std::string());
  }

  /// A 3GPP asset: a version and flags, a language and a string, in UTF-16 after a byte-order mark and in UTF-8 otherwise. The
  /// album can end with the number of the track, and the year is a number without a language.
  void readAsset(const CodedBox &asset, ByteView data)
  {
    TagBlock block(tags_, TagForm::ThreeGppAssets, AssetsBlock);
    const KnownName known {std::string(asset.name), asset.preference};
    const std::string native = nativeName(asset.type);
    if(asset.type == type("yrrc")) {
      if(data.has(4, 2))
        block.add(known, native, std::to_string(data.be16(4)));
      return;
    }
    const std::string language = languageOf(data.be16(4));
    const ByteView text = data.sub(6);
    const bool wide = text.be16(0) == 0xFEFF || text.be16(0) == 0xFFFE;
    block.add(known, native, wide ? fromUtf16WithMark(text) : fromUtf8(text), language);
    if(asset.type == type("albm")) {
      const std::size_t step = wide ? 2 : 1;
      std::size_t end = 0;
      while(text.has(end, step) && (text[end] != 0 || text[end + step - 1] != 0))
        end += step;
      if(text.has(end + step, 1) && text[end + step] > 0)
        block.add("TRACKNUMBER", native, std::to_string(text[end + step]));
    }
  }

  /// Finds the length of the file. \p boxes are those of the movie box, which ends at \p position, and \p hasMedia says whether there are
  /// media before it.
  void readLength(const std::vector<Box> &boxes, std::uint64_t position, bool hasMedia)
  {
    const double length = readMovieHeader(find(boxes, type("mvhd")));
    // Only a movie with this box can go on in fragments.
    const Box *extends = find(boxes, type("mvex"));
    const double withFragments = extends ? lengthWithFragments(*extends) : 0;
    if(withFragments > 0)
      setDuration(withFragments);
    else if(length <= 0)
      readIndexes(boxes, position);
    else if(!extends || (isLengthOfAll(position, hasMedia) && in_.isComplete()))
      setDuration(length);
  }

  /// When the movie was made, its time scale and its length; version 1 has more room for the times. Returns the length in milliseconds,
  /// or zero if it is not known.
  double readMovieHeader(const Box *box)
  {
    const auto bytes = box ? dataOf(*box) : std::nullopt;
    if(!bytes)
      return 0;
    const ByteView data(*bytes);
    const bool isLong = data[0] == 1;
    const std::uint64_t created = isLong ? data.be64(4) : data.be32(4);
    timeScale_ = isLong ? data.be32(20) : data.be32(12);
    const std::uint64_t length = isLong ? data.be64(24) : data.be32(16);
    // Seconds since 1904, or zero if the writer did not say.
    constexpr std::int64_t SECONDS_FROM_1904_TO_1970 = 2082844800;
    if(created > 0 && created <= std::uint64_t {INT64_MAX}) {
      TagBlock block(tags_, TagForm::Mp4MovieHeader);
      block.add("CREATIONTIME", "mvhd", utcTime(static_cast<std::int64_t>(created) - SECONDS_FROM_1904_TO_1970));
    }
    // Every bit set stands for a length that is not known.
    return timeScale_ > 0 && length != (isLong ? UINT64_MAX : UINT32_MAX) ? static_cast<double>(length) * 1000.0 / timeScale_ : 0;
  }

  /// The length of the movie with all of its fragments in milliseconds, or zero if the \c mvex box \p extends does not state it.
  double lengthWithFragments(const Box &extends)
  {
    const auto data = dataOf(extends);
    if(!data || timeScale_ == 0)
      return 0;
    for(const Child &child : childrenOf(*data)) {
      if(child.type == type("mehd"))
        return static_cast<double>(child.data[0] == 1 ? child.data.be64(4) : child.data.be32(4)) * 1000.0 / timeScale_;
    }
    return 0;
  }

  /// Whether the length in the movie header is that of the whole file, when fragments can follow the movie box.
  ///
  /// A writer that has put all media into fragments can only mean their length. But the first part of a movie can also be like a file
  /// without fragments, which is what FFmpeg does unless it is told otherwise, and then the header has the length of that part.
  bool isLengthOfAll(std::uint64_t position, bool hasMedia)
  {
    for(std::size_t i = 0; i < MAX_BOXES; ++i) {
      if(!in_.contains(position, 8))
        return true;
      const auto box = boxAt(position, in_.size());
      if(!box)
        return false;
      if(box->type == type("moof"))
        return !hasMedia;
      hasMedia = hasMedia || box->type == type("mdat");
      position = box->end;
    }
    return false;
  }

  /// What a segment index says of the media it covers.
  struct Index {
    std::uint32_t track = 0;     ///< the ID of the track they are in
    double start = 0;            ///< when they begin to play, in milliseconds
    double end = 0;              ///< when they have played
    std::uint64_t mediaEnd = 0;  ///< where in the file they end
  };

  /// The index with the data \p data, which end at \p end, or nothing if it does not tell the time.
  static std::optional<Index> indexIn(ByteView data, std::uint64_t end)
  {
    // A version and flags, the ID of the track, the time scale, the earliest time and the offset from the index to its media, a
    // reserved number, the number of references and for each its size below a bit for its kind, its length and three more bit fields.
    const bool isLong = data[0] != 0;
    const std::uint32_t scale = data.be32(8);
    if(scale == 0)
      return std::nullopt;
    const std::uint64_t start = isLong ? data.be64(12) : data.be32(12);
    const std::size_t references = isLong ? 28 : 20;
    const std::size_t count = data.be16(references + 2);
    std::uint64_t length = 0;
    std::uint64_t mediaEnd = saturatingAdd(end, isLong ? data.be64(20) : data.be32(16));
    for(std::size_t i = 0; i < count; ++i) {
      mediaEnd = saturatingAdd(mediaEnd, data.be32(references + 4 + 12 * i) & 0x7FFFFFFF);
      length += data.be32(references + 4 + 12 * i + 4);
    }
    const auto milliseconds = [scale](std::uint64_t time) { return static_cast<double>(time) * 1000.0 / scale; };
    return Index {data.be32(4), milliseconds(start), milliseconds(saturatingAdd(start, length)), mediaEnd};
  }

  /// Whether \p indexes have one for every track among \p boxes, those of the movie box. The only track of a file needs none with its
  /// ID, as there is no other the index could be for.
  bool haveAllTracks(const std::vector<Index> &indexes, const std::vector<Box> &boxes)
  {
    // The header is the first box of a track in all but a few files.
    constexpr std::size_t MAX_BOXES_OF_TRACK = 4;
    std::size_t tracks = 0;
    bool haveAll = true;
    for(const Box &box : boxes) {
      if(box.type != type("trak"))
        continue;
      ++tracks;
      const auto parts = boxesIn(box.dataStart, box.end, MAX_BOXES_OF_TRACK);
      const Box *header = find(parts, type("tkhd"));
      const auto data = header ? dataOf(*header) : std::nullopt;
      // The ID is behind a version, flags and two times, which have more room in version 1.
      const std::uint32_t id = data ? ByteView(*data).be32((*data)[0] == 1 ? 20 : 12) : 0;
      haveAll = haveAll && std::any_of(indexes.begin(), indexes.end(), [id](const Index &index) { return index.track == id; });
    }
    return haveAll || tracks == 1;
  }

  /// Whether nothing at \p position and behind it plays: there is only the index for random access, padding and the like.
  bool isBehindMedia(std::uint64_t position)
  {
    for(std::size_t i = 0; i < MAX_BOXES; ++i) {
      if(!in_.contains(position, 8))
        return true;
      const auto box = boxAt(position, in_.size());
      if(!box || box->type == type("moof") || box->type == type("mdat") || box->type == type("sidx") || box->type == type("styp"))
        return false;
      position = box->end;
    }
    return false;
  }

  /// The length of a file whose movie header was written before its media, by the segment indexes. They are between the end of the
  /// movie box, \p position, and the first fragment. \p boxes are those of the movie box.
  ///
  /// A track can have several indexes, one after the other or one for others, and each of them says when its media play. Every track
  /// needs one, because any could be the longest. Indexes can also be for the first segment only, with further ones before each of the
  /// others. They are as many as a file has segments, so its length stays open.
  void readIndexes(const std::vector<Box> &boxes, std::uint64_t position)
  {
    std::vector<Index> indexes;
    for(std::size_t i = 0; i < MAX_BOXES; ++i) {
      const auto box = boxAt(position, in_.size());
      if(!box || box->type == type("moof") || box->type == type("mdat"))
        break;
      if(box->type == type("sidx")) {
        // The media of one that cannot be read could play first or last.
        const auto data = dataOf(*box);
        const auto index = data ? indexIn(*data, box->end) : std::nullopt;
        if(!index)
          return;
        indexes.push_back(*index);
      }
      position = box->end;
    }
    if(indexes.empty() || !haveAllTracks(indexes, boxes))
      return;
    Index whole = indexes.front();
    for(const Index &index : indexes) {
      whole.start = std::min(whole.start, index.start);
      whole.end = std::max(whole.end, index.end);
      whole.mediaEnd = std::max(whole.mediaEnd, index.mediaEnd);
    }
    // A source that has failed can have kept an index.
    if(isBehindMedia(whole.mediaEnd) && in_.isComplete())
      setDuration(whole.end - whole.start);
  }

  std::uint32_t timeScale_ = 0;
  // The covr items of the item list, whose images have not been looked up yet.
  std::vector<Box> covers_;
};

}  // namespace

std::unique_ptr<FormatReader> makeMp4Reader(Reader &in)
{
  return std::make_unique<Mp4Reader>(in);
}

}  // namespace tagcomp
