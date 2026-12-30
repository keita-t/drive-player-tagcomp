// SPDX-License-Identifier: LGPL-2.1-only
#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "formatreader.h"
#include "text.h"

namespace tagcomp {

namespace {

using Guid = std::array<std::uint8_t, 16>;

/// The bytes a file has for a GUID that is written as \p a - \p b - \p c - \p d: the first three numbers are little-endian.
constexpr Guid guid(std::uint32_t a, std::uint16_t b, std::uint16_t c, std::uint64_t d)
{
  Guid bytes {};
  for(std::size_t i = 0; i < 4; ++i)
    bytes[i] = static_cast<std::uint8_t>(a >> (8 * i));
  for(std::size_t i = 0; i < 2; ++i) {
    bytes[4 + i] = static_cast<std::uint8_t>(b >> (8 * i));
    bytes[6 + i] = static_cast<std::uint8_t>(c >> (8 * i));
  }
  for(std::size_t i = 0; i < 8; ++i)
    bytes[8 + i] = static_cast<std::uint8_t>(d >> (8 * (7 - i)));
  return bytes;
}

constexpr Guid HEADER = guid(0x75B22630, 0x668E, 0x11CF, 0xA6D900AA0062CE6C);
constexpr Guid FILE_PROPERTIES = guid(0x8CABDCA1, 0xA947, 0x11CF, 0x8EE400C00C205365);
constexpr Guid CONTENT_DESCRIPTION = guid(0x75B22633, 0x668E, 0x11CF, 0xA6D900AA0062CE6C);
constexpr Guid EXTENDED_CONTENT_DESCRIPTION = guid(0xD2D0A440, 0xE307, 0x11D2, 0x97F000A0C95EA850);
constexpr Guid HEADER_EXTENSION = guid(0x5FBF03B5, 0xA92E, 0x11CF, 0x8EE300C00C205365);
constexpr Guid METADATA = guid(0xC5F8CBEA, 0x5BAF, 0x4877, 0x8467AA8C44FA4CCA);
constexpr Guid METADATA_LIBRARY = guid(0x44231C94, 0x9498, 0x49D1, 0xA1411D134E457054);

// A GUID and a 64-bit size, which counts these as well.
constexpr std::uint64_t OBJECT_HEADER_SIZE = 24;
// The Header Object's own fields: its header, the number of objects in it and two reserved bytes.
constexpr std::uint64_t HEADER_FIELDS_SIZE = 30;
// Those of the Header Extension Object behind its header: a GUID, a reserved number and the size of the objects in it.
constexpr std::uint64_t EXTENSION_FIELDS_SIZE = 22;
// Language, stream, length of the name, type and length of the value.
constexpr std::uint64_t RECORD_HEADER_SIZE = 12;

// Objects looked at, on either level; writers put about a dozen into a file.
constexpr std::size_t MAX_OBJECTS = 64;
// Attributes looked at in one object. Tagged files have a few dozen, files of broadcast recorders some more.
constexpr std::size_t MAX_ATTRIBUTES = 256;

// How much of a picture's value is read to find where its image starts.
constexpr std::uint64_t PICTURE_PREFIX_SIZE = 4096;

enum ValueType { Unicode = 0, Binary = 1, Boolean = 2, DWord = 3, QWord = 4, Word = 5 };

// The preference of a name that only counts when no object has the usual one.
constexpr int LAST = 900;

// Windows Media names, and those of other writers for the same things. FFmpeg knows no "WM/Year" and writes "date".
constexpr CodedName ATTRIBUTES[] = {
  {"Title", "TITLE"},
  {"Author", "ARTIST"},
  {"Copyright", "COPYRIGHT"},
  {"Description", "COMMENT"},
  {"WM/AlbumTitle", "ALBUM"},
  {"WM/AlbumArtist", "ALBUMARTIST"},
  {"WM/Genre", "GENRE"},
  {"WM/Year", "DATE"},
  {"date", "DATE", LAST},
  {"WM/OriginalReleaseYear", "ORIGINALDATE"},
  {"WM/TrackNumber", "TRACKNUMBER"},
  {"WM/Track", "TRACKNUMBER", LAST},
  {"WM/PartOfSet", "DISCNUMBER"},
  {"WM/SetSubTitle", "DISCSUBTITLE"},
  {"WM/SubTitle", "SUBTITLE"},
  {"WM/Composer", "COMPOSER"},
  {"WM/Conductor", "CONDUCTOR"},
  {"WM/Writer", "LYRICIST"},
  {"WM/ModifiedBy", "REMIXER"},
  {"WM/Producer", "PRODUCER"},
  {"WM/Publisher", "LABEL"},
  {"WM/ContentGroupDescription", "GROUPING"},
  {"WM/BeatsPerMinute", "BPM"},
  {"WM/InitialKey", "INITIALKEY"},
  {"WM/Mood", "MOOD"},
  {"WM/Lyrics", "LYRICS"},
  {"WM/Language", "LANGUAGE"},
  {"WM/ISRC", "ISRC"},
  {"WM/EncodedBy", "ENCODEDBY"},
  {"WM/EncodingSettings", "ENCODING"},
  {"WM/Media", "MEDIA"},
  {"WM/TitleSortOrder", "TITLESORT"},
  {"WM/ArtistSortOrder", "ARTISTSORT"},
  {"WM/AlbumSortOrder", "ALBUMSORT"},
  {"WM/AlbumArtistSortOrder", "ALBUMARTISTSORT"},
  {"WM/IsCompilation", "COMPILATION"},
};

struct Object {
  Guid type {};
  std::uint64_t dataStart = 0;
  std::uint64_t dataSize = 0;
};

/// ASF, the container of WMA and WMV.
///
/// A file starts with a Header Object, whose children describe it, and goes on with the media. Everything read
/// here is in the Header Object. A value can be stated in the Content Description, in the Extended Content Description, which
/// holds values up to 64 KiB, and in the two objects inside the Header Extension, where larger ones go.
class AsfReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    const auto bytes = in_.read(0, HEADER_FIELDS_SIZE);
    if(!bytes || !std::equal(HEADER.begin(), HEADER.end(), bytes->begin()))
      return false;
    const ByteView header(*bytes);
    const std::uint64_t size = header.le64(16);
    if(size < HEADER_FIELDS_SIZE)
      return false;
    const auto objects = objectsIn(HEADER_FIELDS_SIZE, std::min(size, in_.size()), header.le32(24));

    if(const auto data = dataOf(find(objects, FILE_PROPERTIES)))
      readFileProperties(*data);
    if(const auto data = dataOf(find(objects, CONTENT_DESCRIPTION)))
      readContentDescription(*data);
    if(const Object *object = find(objects, EXTENDED_CONTENT_DESCRIPTION)) {
      if(const auto data = dataOf(object))
        readDescriptors(*data, object->dataStart);
    }
    if(const Object *extension = find(objects, HEADER_EXTENSION)) {
      const auto inside = objectsInExtension(*extension);
      if(const Object *object = find(inside, METADATA))
        readRecords(*object, 2);
      if(const Object *object = find(inside, METADATA_LIBRARY))
        readRecords(*object, 3);
    }
    return true;
  }

private:
  /// The objects from \p start to \p end, no more than \p count. The walk stops at one that is smaller than its header.
  std::vector<Object> objectsIn(std::uint64_t start, std::uint64_t end, std::uint64_t count)
  {
    std::vector<Object> objects;
    std::uint64_t position = start;
    while(objects.size() < std::min<std::uint64_t>(count, MAX_OBJECTS) && position < end && end - position >= OBJECT_HEADER_SIZE) {
      const auto header = in_.read(position, OBJECT_HEADER_SIZE);
      if(!header)
        break;
      const std::uint64_t size = ByteView(*header).le64(16);
      if(size < OBJECT_HEADER_SIZE)
        break;
      Object object;
      std::copy_n(header->begin(), object.type.size(), object.type.begin());
      object.dataStart = position + OBJECT_HEADER_SIZE;
      object.dataSize = size - OBJECT_HEADER_SIZE;
      objects.push_back(object);
      position = saturatingAdd(position, size);
    }
    return objects;
  }

  std::vector<Object> objectsInExtension(const Object &extension)
  {
    const auto fields = in_.read(extension.dataStart, EXTENSION_FIELDS_SIZE);
    if(!fields)
      return {};
    const std::uint64_t start = extension.dataStart + EXTENSION_FIELDS_SIZE;
    const std::uint64_t end = std::min({start + ByteView(*fields).le32(18), saturatingAdd(extension.dataStart, extension.dataSize), in_.size()});
    return objectsIn(start, end, MAX_OBJECTS);
  }

  static const Object *find(const std::vector<Object> &objects, const Guid &type)
  {
    const auto found = std::find_if(objects.begin(), objects.end(), [&type](const Object &object) { return object.type == type; });
    return found == objects.end() ? nullptr : &*found;
  }

  std::optional<Bytes> dataOf(const Object *object)
  {
    return object ? in_.readText(object->dataStart, object->dataSize) : std::nullopt;
  }

  void readFileProperties(ByteView data)
  {
    // The file's ID and size, when it was created, the number of its packets, how long it plays, how long it takes to send,
    // how much of that the player buffers before it starts, and flags. The times are in units of 100 ns, the buffer is in
    // milliseconds and part of the playing time.
    if(!data.has(0, 68))
      return;
    constexpr std::uint32_t BROADCAST = 1;
    const std::uint64_t playing = data.le64(40);
    const std::uint64_t buffered = data.le64(56);
    // A broadcast was written while it was going on: nobody knew its length.
    if(!(data.le32(64) & BROADCAST) && playing <= std::uint64_t {INT64_MAX} && playing / 10000 > buffered)
      setDuration(static_cast<double>(playing / 10000 - buffered));
    constexpr std::int64_t SECONDS_FROM_1601_TO_1970 = 11644473600;
    TagBlock block(tags_, TagForm::AsfFileProperties);
    block.add("CREATIONTIME", "Creation Date", utcTime(static_cast<std::int64_t>(data.le64(24) / 10000000) - SECONDS_FROM_1601_TO_1970));
  }

  void readContentDescription(ByteView data)
  {
    // Five lengths and then as many strings.
    constexpr std::pair<const char *, const char *> FIELDS[] = {
      {"TITLE", "Title"}, {"ARTIST", "Author"}, {"COPYRIGHT", "Copyright"}, {"COMMENT", "Description"}, {"", "Rating"}};
    TagBlock block(tags_, TagForm::AsfContentDescription);
    std::size_t position = 10;
    for(std::size_t i = 0; i < std::size(FIELDS); ++i) {
      const std::size_t length = data.le16(2 * i);
      if(!data.has(position, length))
        return;
      block.add(FIELDS[i].first, FIELDS[i].second, fromUtf16Le(data.sub(position, length)));
      position += length;
    }
  }

  /// The Extended Content Description, whose data \p data start at \p offset of the file.
  void readDescriptors(ByteView data, std::uint64_t offset)
  {
    TagBlock block(tags_, TagForm::AsfAttributes, 1);
    const std::size_t count = std::min<std::size_t>(data.le16(0), MAX_ATTRIBUTES);
    std::size_t position = 2;
    for(std::size_t i = 0; i < count && data.has(position, 2); ++i) {
      const std::size_t nameLength = data.le16(position);
      const std::size_t typeAt = position + 2 + nameLength;
      if(!data.has(typeAt, 4))
        return;
      const std::string name = fromUtf16Le(data.sub(position + 2, nameLength));
      const unsigned type = data.le16(typeAt);
      const std::size_t length = data.le16(typeAt + 2);
      position = typeAt + 4;
      if(!data.has(position, length))
        return;
      const ByteView value = data.sub(position, length);
      if(name == "WM/Picture")
        addPicture(value, offset + position, length);
      else
        addAttribute(block, name, type, value);
      position += length;
    }
  }

  /// The Metadata or the Metadata Library Object. Its values are read one by one, because a cover can be among them.
  void readRecords(const Object &object, int rank)
  {
    const auto stated = in_.read(object.dataStart, 2);
    if(!stated)
      return;
    TagBlock block(tags_, TagForm::AsfAttributes, rank);
    const std::uint64_t end = std::min(saturatingAdd(object.dataStart, object.dataSize), in_.size());
    const std::size_t count = std::min<std::size_t>(ByteView(*stated).le16(0), MAX_ATTRIBUTES);
    std::uint64_t position = object.dataStart + 2;
    for(std::size_t i = 0; i < count; ++i) {
      const auto bytes = in_.read(position, RECORD_HEADER_SIZE);
      if(!bytes)
        return;
      const ByteView header(*bytes);
      const unsigned stream = header.le16(2);
      const std::size_t nameLength = header.le16(4);
      const unsigned type = header.le16(6);
      const std::uint64_t length = header.le32(8);
      const std::uint64_t valueAt = position + RECORD_HEADER_SIZE + nameLength;
      if(valueAt + length > end)
        return;
      // An attribute with the number of a stream describes that and not the file.
      if(stream == 0) {
        const auto nameBytes = in_.read(position + RECORD_HEADER_SIZE, nameLength);
        if(!nameBytes)
          return;
        const std::string name = fromUtf16Le(*nameBytes);
        if(name == "WM/Picture") {
          if(const auto prefix = in_.read(valueAt, static_cast<std::size_t>(std::min(length, PICTURE_PREFIX_SIZE))))
            addPicture(*prefix, valueAt, length);
        }
        else if(type != Binary) {
          if(const auto value = in_.readText(valueAt, length))
            addAttribute(block, name, type, *value);
        }
      }
      position = valueAt + length;
    }
  }

  static void addAttribute(TagBlock &block, const std::string &name, unsigned type, ByteView value)
  {
    std::string text;
    if(type == Unicode)
      text = fromUtf16Le(value);
    else if(type == Boolean || type == DWord || type == QWord || type == Word)
      // The width of a number depends on its type and, for a boolean, on the object it is in.
      text = std::to_string(value.le(0, std::min<std::size_t>(value.size(), 8)));
    if(name == "WM/Track") {
      // The predecessor of "WM/TrackNumber" counts from zero.
      const std::string stated = trimmed(text);
      const bool isNumber = !stated.empty() && stated.size() < 9 && stated.find_first_not_of("0123456789") == std::string::npos;
      text = isNumber ? std::to_string(std::stoul(stated) + 1) : std::string();
    }
    const CodedName *code = findCode(ATTRIBUTES, name);
    block.add(code ? KnownName {std::string(code->name), code->preference} : KnownName {}, name, text);
  }

  /// Adds the picture whose value starts with \p prefix, has \p length bytes in all and is at \p offset of the file: what it
  /// shows, the size of the image, its media type, a description and the image.
  void addPicture(ByteView prefix, std::uint64_t offset, std::uint64_t length)
  {
    const auto end = [prefix](std::size_t position) {
      while(prefix.has(position, 2) && prefix.le16(position) != 0)
        position += 2;
      return position;
    };
    const std::uint64_t size = prefix.le32(1);
    const std::size_t typeEnd = end(5);
    const std::size_t descriptionEnd = end(typeEnd + 2);
    const std::uint64_t imageAt = descriptionEnd + 2;
    if(!prefix.has(descriptionEnd, 2) || size == 0 || imageAt + size > length)
      return;
    Picture picture;
    picture.type = static_cast<PictureType>(prefix[0] <= 20 ? prefix[0] : 0);
    picture.mimeType = imageType(fromUtf16Le(prefix.sub(5, typeEnd - 5)));
    picture.description = trimmed(fromUtf16Le(prefix.sub(typeEnd + 2, descriptionEnd - typeEnd - 2)));
    pictures_.push_back(PictureAccess::at(std::move(picture), offset + imageAt, size));
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeAsfReader(Reader &in)
{
  return std::make_unique<AsfReader>(in);
}

}  // namespace tagcomp
