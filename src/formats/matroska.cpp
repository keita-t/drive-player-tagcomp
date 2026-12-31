// SPDX-License-Identifier: Apache-2.0
#include <algorithm>
#include <deque>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

/// The IDs of the elements looked at, with their length markers as the specification writes them.
namespace id {
  constexpr std::uint32_t EBML = 0x1A45DFA3;
  constexpr std::uint32_t DOC_TYPE = 0x4282;
  constexpr std::uint32_t VOID = 0xEC;
  constexpr std::uint32_t SEGMENT = 0x18538067;
  constexpr std::uint32_t SEEK_HEAD = 0x114D9B74;
  constexpr std::uint32_t SEEK = 0x4DBB;
  constexpr std::uint32_t SEEK_ID = 0x53AB;
  constexpr std::uint32_t SEEK_POSITION = 0x53AC;
  constexpr std::uint32_t INFO = 0x1549A966;
  constexpr std::uint32_t TIMESTAMP_SCALE = 0x2AD7B1;
  constexpr std::uint32_t DURATION = 0x4489;
  constexpr std::uint32_t DATE_UTC = 0x4461;
  constexpr std::uint32_t TITLE = 0x7BA9;
  constexpr std::uint32_t CLUSTER = 0x1F43B675;
  constexpr std::uint32_t TAGS = 0x1254C367;
  constexpr std::uint32_t TAG = 0x7373;
  constexpr std::uint32_t TARGETS = 0x63C0;
  constexpr std::uint32_t TARGET_TYPE_VALUE = 0x68CA;
  constexpr std::uint32_t TAG_TRACK_UID = 0x63C5;
  constexpr std::uint32_t TAG_EDITION_UID = 0x63C9;
  constexpr std::uint32_t TAG_CHAPTER_UID = 0x63C4;
  constexpr std::uint32_t TAG_ATTACHMENT_UID = 0x63C6;
  constexpr std::uint32_t SIMPLE_TAG = 0x67C8;
  constexpr std::uint32_t TAG_NAME = 0x45A3;
  constexpr std::uint32_t TAG_LANGUAGE = 0x447A;
  constexpr std::uint32_t TAG_LANGUAGE_BCP47 = 0x447B;
  constexpr std::uint32_t TAG_STRING = 0x4487;
  constexpr std::uint32_t ATTACHMENTS = 0x1941A469;
  constexpr std::uint32_t ATTACHED_FILE = 0x61A7;
  constexpr std::uint32_t FILE_DESCRIPTION = 0x467E;
  constexpr std::uint32_t FILE_NAME = 0x466E;
  constexpr std::uint32_t FILE_MEDIA_TYPE = 0x4660;
  constexpr std::uint32_t FILE_DATA = 0x465C;
}

/// The header of an element. The size is missing for one written with an unknown size, as live recordings
/// have them: its end can only be found by parsing through it.
struct Header {
  std::uint32_t id = 0;
  std::optional<std::uint64_t> size;
  std::size_t length = 0;
};

// An ID of at most 4 bytes and a size of at most 8.
constexpr std::size_t MAX_ID_LENGTH = 4;
constexpr std::size_t MAX_SIZE_LENGTH = 8;
constexpr std::size_t MAX_HEADER_LENGTH = MAX_ID_LENGTH + MAX_SIZE_LENGTH;

/// The length of the variable-length integer that starts with \p first, which its leading zero bits tell; 0 for none.
std::size_t vintLength(std::uint8_t first)
{
  for(std::size_t length = 1; length <= 8; ++length) {
    if(first & (0x100U >> length))
      return length;
  }
  return 0;
}

/// The header at the start of \p bytes.
std::optional<Header> parseHeader(ByteView bytes)
{
  const std::size_t idLength = vintLength(bytes[0]);
  if(idLength == 0 || idLength > MAX_ID_LENGTH || !bytes.has(idLength, 1))
    return std::nullopt;
  const std::size_t sizeLength = vintLength(bytes[idLength]);
  if(sizeLength == 0 || !bytes.has(idLength, sizeLength))
    return std::nullopt;
  Header header;
  header.id = static_cast<std::uint32_t>(bytes.be(0, idLength));
  header.length = idLength + sizeLength;
  const std::uint64_t mask = (std::uint64_t {1} << (7 * sizeLength)) - 1;
  const std::uint64_t size = bytes.be(idLength, sizeLength) & mask;
  // Every bit set is the reserved value for an unknown size.
  if(size != mask)
    header.size = size;
  return header;
}

/// An element in the file.
struct Element {
  std::uint32_t id = 0;
  std::uint64_t position = 0;
  std::uint64_t dataStart = 0;
  std::optional<std::uint64_t> size;

  std::optional<std::uint64_t> end() const
  {
    return size ? std::optional<std::uint64_t>(saturatingAdd(dataStart, *size)) : std::nullopt;
  }
};

std::optional<Element> elementAt(Reader &in, std::uint64_t position)
{
  if(position >= in.size())
    return std::nullopt;
  const auto bytes = in.read(position, static_cast<std::size_t>(std::min<std::uint64_t>(MAX_HEADER_LENGTH, in.size() - position)));
  const auto header = bytes ? parseHeader(*bytes) : std::nullopt;
  if(!header)
    return std::nullopt;
  return Element {header->id, position, position + header->length, header->size};
}

/// The data of \p element, if it is not larger than text may be.
std::optional<Bytes> dataOf(Reader &in, const Element &element)
{
  return element.size ? in.readText(element.dataStart, *element.size) : std::nullopt;
}

/// A child of an element that was read whole.
struct Child {
  std::uint32_t id = 0;
  ByteView data;

  std::uint64_t number() const { return data.size() <= 8 ? data.be(0, data.size()) : 0; }

  double real() const
  {
    if(data.size() == 4)
      return static_cast<double>(floatOf(data.be32(0)));
    return data.size() == 8 ? doubleOf(data.be64(0)) : 0;
  }

  std::string text() const { return fromUtf8(data); }
};

/// The children in \p data, up to the first that is malformed or does not fit: beyond it, the layout
/// of the parent cannot be trusted.
std::vector<Child> childrenOf(ByteView data)
{
  std::vector<Child> children;
  while(!data.empty()) {
    const auto header = parseHeader(data);
    if(!header || !header->size || *header->size > data.size() - header->length)
      break;
    const auto size = static_cast<std::size_t>(*header->size);
    children.push_back({header->id, data.sub(header->length, size)});
    data = data.sub(header->length + size);
  }
  return children;
}

const Child *find(const std::vector<Child> &children, std::uint32_t id)
{
  const auto found = std::find_if(children.begin(), children.end(), [id](const Child &child) { return child.id == id; });
  return found == children.end() ? nullptr : &*found;
}

// Elements looked at before the first cluster; muxers write fewer than ten.
constexpr int MAX_TOP_LEVEL_ELEMENTS = 64;
// Seek heads followed: the first one and a few it may point to.
constexpr int MAX_SEEK_HEADS = 4;
// Seek entries checked in all of them.
constexpr int MAX_SEEK_ENTRIES = 64;
// Tags elements read. The specification allows several, writers have one.
constexpr std::size_t MAX_TAGS_ELEMENTS = 4;
constexpr int MAX_ATTACHMENTS = 256;
constexpr int MAX_FIELDS_OF_ATTACHMENT = 16;

// What names mean at the level of the track, and what the same ones mean at that of the album.
constexpr CodedName TRACK_NAMES[] = {
  {"TITLE", "TITLE"},
  {"ARTIST", "ARTIST"},
  {"PART_NUMBER", "TRACKNUMBER"},
  {"TOTAL_PARTS", "TRACKTOTAL"},
};
constexpr CodedName ALBUM_NAMES[] = {
  {"TITLE", "ALBUM"},
  {"ARTIST", "ALBUMARTIST"},
  {"PART_NUMBER", "DISCNUMBER"},
  {"TOTAL_PARTS", "DISCTOTAL"},
};

// Those that mean the same at either level. The date a file is known by is that of its release, then the one it was recorded at.
constexpr CodedName COMMON_NAMES[] = {
  {"DATE_RELEASED", "RELEASEDATE"},
  {"DATE_RECORDED", "DATE", 2},
  {"DATE", "DATE", 4},
  {"ALBUM", "ALBUM", 1},
  {"ENCODER", "ENCODEDBY"},
  {"ENCODER_SETTINGS", "ENCODING"},
  {"CATALOG_NUMBER", "CATALOGNUMBER"},
  {"INITIAL_KEY", "INITIALKEY"},
};

/// Matroska and WebM.
///
/// A file is an EBML header and a segment, whose children can come in any order: writers put the information
/// first, but the tags and attachments before the first cluster or after the last one, and a seek head says
/// where. So the reader walks the children up to the first cluster, follows the seek heads it has met, and
/// takes what neither leads to as absent: the clusters are the media, and finding a way through
/// them would mean reading through all of the file.
class MatroskaReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    const auto header = elementAt(in_, 0);
    if(!header || header->id != id::EBML || !header->end())
      return false;
    if(const auto data = dataOf(in_, *header)) {
      const auto fields = childrenOf(*data);
      const Child *type = find(fields, id::DOC_TYPE);
      const std::string docType = type ? type->text() : "matroska";
      if(docType != "matroska" && docType != "webm")
        return false;
    }
    const auto segment = segmentAt(*header->end());
    if(!segment)
      return false;
    segmentStart_ = segment->dataStart;
    segmentEnd_ = std::min(segment->end().value_or(in_.size()), in_.size());

    walkTopLevel();
    for(int i = 0; i < MAX_SEEK_HEADS && !seekHeads_.empty(); ++i) {
      const Element seekHead = seekHeads_.front();
      seekHeads_.pop_front();
      followSeekHead(seekHead);
    }

    if(info_)
      readInfo(*info_);
    std::sort(tagsElements_.begin(), tagsElements_.end(), [](const Element &a, const Element &b) { return a.position < b.position; });
    for(std::size_t i = 0; i < std::min(tagsElements_.size(), MAX_TAGS_ELEMENTS); ++i)
      readTags(tagsElements_[i]);
    return true;
  }

  std::optional<Picture> nextPicture() override
  {
    if(!attachments_)
      findAttachments();
    while(attachments_ && attachmentPosition_ < attachmentsEnd_ && attachmentCount_ < MAX_ATTACHMENTS) {
      ++attachmentCount_;
      const auto element = elementAt(in_, attachmentPosition_);
      attachmentPosition_ = element ? element->end().value_or(attachmentsEnd_) : attachmentsEnd_;
      if(element && element->id == id::ATTACHED_FILE) {
        if(auto picture = pictureIn(*element))
          return picture;
      }
    }
    return std::nullopt;
  }

private:
  /// The segment after the EBML header, past any padding between them.
  std::optional<Element> segmentAt(std::uint64_t position)
  {
    for(int i = 0; i < MAX_TOP_LEVEL_ELEMENTS; ++i) {
      const auto element = elementAt(in_, position);
      if(!element || element->id == id::SEGMENT)
        return element;
      if(element->id != id::VOID || !element->end())
        break;
      position = *element->end();
    }
    return std::nullopt;
  }

  void walkTopLevel()
  {
    std::uint64_t position = segmentStart_;
    for(int i = 0; i < MAX_TOP_LEVEL_ELEMENTS && position < segmentEnd_; ++i) {
      const auto element = elementAt(in_, position);
      if(!element || element->id == id::CLUSTER)
        return;
      take(*element);
      if(!element->end())
        return;
      position = *element->end();
    }
  }

  /// Looks at the elements \p seekHead points to. An entry only counts if the element it names is there: some
  /// tools move or remove elements without changing the seek head.
  void followSeekHead(const Element &seekHead)
  {
    const auto data = dataOf(in_, seekHead);
    if(!data)
      return;
    for(const Child &seek : childrenOf(*data)) {
      if(seek.id != id::SEEK)
        continue;
      const auto fields = childrenOf(seek.data);
      const Child *target = find(fields, id::SEEK_ID);
      const Child *offset = find(fields, id::SEEK_POSITION);
      if(!target || !offset)
        continue;
      const std::uint64_t position = saturatingAdd(segmentStart_, offset->number());
      if(position >= segmentEnd_ || seen_.count(position) != 0)
        continue;
      const std::uint64_t claimed = target->number();
      if(claimed == id::ATTACHMENTS) {
        // Checking it would read a part of the file that is only needed for pictures.
        if(claimedAttachments_.size() < static_cast<std::size_t>(MAX_SEEK_ENTRIES))
          claimedAttachments_.push_back(position);
        continue;
      }
      if(claimed != id::INFO && claimed != id::TAGS && claimed != id::SEEK_HEAD)
        continue;
      if(checkedEntries_++ >= MAX_SEEK_ENTRIES)
        return;
      const auto element = elementAt(in_, position);
      if(element && element->id == claimed)
        take(*element);
    }
  }

  /// Remembers \p element if it is one of those that hold metadata.
  void take(const Element &element)
  {
    if(!seen_.insert(element.position).second)
      return;
    switch(element.id) {
    case id::INFO:
      if(!info_)
        info_ = element;
      break;
    case id::TAGS:
      tagsElements_.push_back(element);
      break;
    case id::ATTACHMENTS:
      if(!attachments_)
        openAttachments(element);
      break;
    case id::SEEK_HEAD:
      seekHeads_.push_back(element);
      break;
    default:
      break;
    }
  }

  void readInfo(const Element &element)
  {
    const auto data = dataOf(in_, element);
    if(!data)
      return;
    const auto fields = childrenOf(*data);
    const Child *scale = find(fields, id::TIMESTAMP_SCALE);
    const double nanoseconds = scale && scale->number() > 0 ? static_cast<double>(scale->number()) : 1000000.0;
    if(const Child *length = find(fields, id::DURATION))
      setDuration(length->real() * nanoseconds / 1000000.0);

    // The title of the segment stands behind the one of any tag.
    TagBlock block(tags_, TagForm::MatroskaInfo, 1);
    if(const Child *title = find(fields, id::TITLE))
      block.add("TITLE", "Title", title->text());
    // Nanoseconds since the beginning of 2001, signed.
    if(const Child *date = find(fields, id::DATE_UTC); date && date->data.size() == 8) {
      constexpr std::int64_t SECONDS_TO_2001 = 978307200;
      block.add("CREATIONTIME", "DateUTC", utcTime(static_cast<std::int64_t>(date->data.be64(0)) / 1000000000 + SECONDS_TO_2001));
    }
  }

  void readTags(const Element &element)
  {
    const auto data = dataOf(in_, element);
    if(!data)
      return;
    TagBlock block(tags_, TagForm::MatroskaTags);
    for(const Child &tag : childrenOf(*data)) {
      if(tag.id != id::TAG)
        continue;
      const auto fields = childrenOf(tag.data);
      std::uint64_t level = TRACK;
      bool levelStated = false;
      if(const Child *targets = find(fields, id::TARGETS)) {
        const auto conditions = childrenOf(targets->data);
        if(std::any_of(conditions.begin(), conditions.end(), namesPart))
          continue;
        if(const Child *stated = find(conditions, id::TARGET_TYPE_VALUE)) {
          level = stated->number();
          levelStated = true;
        }
      }
      const std::string prefix = levelStated ? std::to_string(level) + '/' : std::string();
      for(const Child &simple : fields) {
        if(simple.id == id::SIMPLE_TAG)
          readSimpleTag(block, simple.data, level, prefix);
      }
    }
  }

  /// Whether the target \p condition names a track, an edition, a chapter or an attachment. A tag with one describes that and not the
  /// file. Zero stands for all of them.
  static bool namesPart(const Child &condition)
  {
    return (condition.id == id::TAG_TRACK_UID || condition.id == id::TAG_EDITION_UID || condition.id == id::TAG_CHAPTER_UID ||
            condition.id == id::TAG_ATTACHMENT_UID) &&
           condition.number() != 0;
  }

  static void readSimpleTag(TagBlock &block, ByteView data, std::uint64_t level, const std::string &prefix)
  {
    const auto parts = childrenOf(data);
    const Child *name = find(parts, id::TAG_NAME);
    const Child *value = find(parts, id::TAG_STRING);
    if(!name || !value)
      return;
    const Child *language = find(parts, id::TAG_LANGUAGE_BCP47);
    if(!language)
      language = find(parts, id::TAG_LANGUAGE);
    const std::string native = trimmed(name->text());
    const std::string spoken = language ? trimmed(language->text()) : std::string();
    block.add(nameFor(upperCase(native), level), prefix + native, value->text(), spoken == "und" ? std::string() : spoken);
  }

  // Values of TargetTypeValue.
  static constexpr std::uint64_t TRACK = 30;
  static constexpr std::uint64_t ALBUM = 50;

  /// What the tag \p name means at \p level. The specification gives the parts of an album one set of names: TITLE at the level of
  /// the album is the album's title. Writers that do not use levels, FFmpeg among them, put everything at
  /// the level of the track, under names of their own like ALBUM.
  static KnownName nameFor(const std::string &name, std::uint64_t level)
  {
    if(level != TRACK && level != ALBUM)
      return {};
    KnownName known = level == ALBUM ? knownName(ALBUM_NAMES, name) : knownName(TRACK_NAMES, name);
    if(!known.name.empty())
      return known;
    known = knownName(COMMON_NAMES, name);
    if(known.name.empty())
      known = freeFormName(name);
    // What the album says of all its tracks stands behind what the track says itself.
    if(level == ALBUM)
      ++known.preference;
    return known;
  }

  void openAttachments(const Element &element)
  {
    attachments_ = element;
    attachmentPosition_ = element.dataStart;
    attachmentsEnd_ = std::min(element.end().value_or(element.dataStart), segmentEnd_);
  }

  /// Looks where the seek heads say the attachments are.
  void findAttachments()
  {
    for(const std::uint64_t position : std::exchange(claimedAttachments_, {})) {
      const auto element = elementAt(in_, position);
      if(element && element->id == id::ATTACHMENTS) {
        openAttachments(*element);
        return;
      }
    }
  }

  /// The attached file \p file if it is an image. Only its fields are read, not the image: attachments can also
  /// be fonts, larger than everything else that is read of a file.
  std::optional<Picture> pictureIn(const Element &file)
  {
    std::optional<std::string> name;
    std::optional<std::string> type;
    std::optional<std::string> description;
    std::optional<Element> data;
    std::uint64_t position = file.dataStart;
    const std::uint64_t end = file.end().value_or(file.dataStart);
    // The image is mostly the last field. Looking behind it only pays while something it needs is missing.
    for(int i = 0; i < MAX_FIELDS_OF_ATTACHMENT && position < end && !(name && type && data); ++i) {
      const auto field = elementAt(in_, position);
      if(!field)
        break;
      const auto text = [&]() -> std::optional<std::string> {
        const auto bytes = dataOf(in_, *field);
        return bytes ? std::optional<std::string>(trimmed(fromUtf8(*bytes))) : std::nullopt;
      };
      if(field->id == id::FILE_NAME)
        name = text();
      else if(field->id == id::FILE_MEDIA_TYPE)
        type = text();
      else if(field->id == id::FILE_DESCRIPTION)
        description = text();
      else if(field->id == id::FILE_DATA)
        data = field;
      if(!field->end())
        break;
      position = *field->end();
    }
    if(!data || !type || !data->size || *data->size == 0 || !in_.contains(data->dataStart, *data->size))
      return std::nullopt;
    Picture picture;
    picture.mimeType = imageType(*type);
    if(picture.mimeType.rfind("image/", 0) != 0 || type->find('/') == std::string::npos)
      return std::nullopt;
    picture.fileName = name.value_or("");
    picture.description = description.value_or("");
    const int rank = coverRank(picture.fileName);
    if(rank == PictureAccess::FRONT_COVER)
      picture.type = PictureType::FrontCover;
    Picture found = PictureAccess::at(std::move(picture), data->dataStart, *data->size);
    PictureAccess::setRank(found, rank);
    return found;
  }

  /// How much a file name says that the image is the cover. The specification names the cover "cover", one in
  /// landscape format "cover_land" and small ones "small_cover".
  static int coverRank(const std::string &fileName)
  {
    const std::string stem = upperCase(std::string_view(fileName).substr(0, fileName.rfind('.')));
    if(stem == "COVER")
      return PictureAccess::FRONT_COVER;
    if(stem.rfind("COVER", 0) == 0)
      return 1;
    return stem.find("COVER") != std::string::npos ? 2 : 3;
  }

  std::uint64_t segmentStart_ = 0;
  std::uint64_t segmentEnd_ = 0;
  std::optional<Element> info_;
  std::vector<Element> tagsElements_;
  std::deque<Element> seekHeads_;
  std::set<std::uint64_t> seen_;
  int checkedEntries_ = 0;

  std::vector<std::uint64_t> claimedAttachments_;
  std::optional<Element> attachments_;
  std::uint64_t attachmentPosition_ = 0;
  std::uint64_t attachmentsEnd_ = 0;
  int attachmentCount_ = 0;
};

}  // namespace

std::unique_ptr<FormatReader> makeMatroskaReader(Reader &in)
{
  return std::make_unique<MatroskaReader>(in);
}

}  // namespace tagcomp
