// SPDX-License-Identifier: Apache-2.0
#include <tagcomp/mediafile.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "core/bytes.h"
#include "core/reader.h"
#include "core/text.h"
#include "formats/formatreader.h"
#include "formats/vgm.h"

namespace tagcomp {

namespace {

// The longest beginning a format is recognised by.
constexpr std::size_t MAGIC_SIZE = 16;

std::optional<Format> formatOf(ByteView start)
{
  using namespace std::literals;
  if(start.contains("\x1A\x45\xDF\xA3"sv))
    return Format::Matroska;
  if((start.contains("RIFF"sv) || start.contains("RF64"sv) || start.contains("BW64"sv)) && start.contains("WAVE"sv, 8))
    return Format::Wave;
  if(start.contains("RIFF"sv) && start.contains("AVI "sv, 8))
    return Format::Avi;
  if(start.contains("RIFF"sv) && start.contains("RMID"sv, 8))
    return Format::RiffMidi;
  if(start.contains("riff\x2E\x91\xCF\x11\xA5\xD6\x28\xDB\x04\xC1\x00\x00"sv))
    return Format::Wave64;
  if(start.contains("\x30\x26\xB2\x75\x8E\x66\xCF\x11\xA6\xD9\x00\xAA\x00\x62\xCE\x6C"sv))
    return Format::Asf;
  if(start.contains("OggS\0"sv))
    return Format::Ogg;
  if(start.contains("caff"sv))
    return Format::Caf;
  if(start.contains("FLV"sv))
    return Format::Flv;
  if(start.contains(".RMF"sv))
    return Format::RealMedia;
  if(start.contains("ea3"sv) || start.contains("EA3"sv))
    return Format::Oma;
  if(start.contains("MThd"sv))
    return Format::Midi;
  if(start.contains("tBaK"sv))
    return Format::Tak;
  // The version behind the magic, which is a word, has eight digits.
  if(start.contains("TWIN"sv) && start.has(4, 8) && hasOnlyDigits(start.sub(4, 8).chars()))
    return Format::TwinVq;
  if(start.contains("GYMX"sv))
    return Format::Gym;
  // The second is a file of gzip, which can have anything inside. The reader finds out.
  if(start.contains("Vgm "sv) || start.contains("\x1F\x8B\x08"sv))
    return Format::Vgm;
  // The kinds of box a file of the MP4 family starts with. Only newer ones start with the box that says so.
  for(const std::string_view box : {"ftyp"sv, "moov"sv, "mdat"sv, "free"sv, "skip"sv, "wide"sv, "pnot"sv, "uuid"sv}) {
    if(start.contains(box, 4))
      return Format::Mp4;
  }
  return std::nullopt;
}

std::optional<Format> formatIn(Reader &in)
{
  const auto start = in.read(0, static_cast<std::size_t>(std::min<std::uint64_t>(in.size(), MAGIC_SIZE)));
  return start ? formatOf(*start) : std::nullopt;
}

std::unique_ptr<FormatReader> makeReader(Format format, Reader &in)
{
  switch(format) {
  case Format::Matroska: return makeMatroskaReader(in);
  case Format::Wave:
  case Format::Avi:
  case Format::Wave64:
  case Format::RiffMidi: return makeRiffReader(in);
  case Format::Tak: return makeTakReader(in);
  case Format::TwinVq: return makeVqfReader(in);
  case Format::Gym: return makeGymReader(in);
  case Format::Vgm: return makeVgmReader(in);
  case Format::Asf: return makeAsfReader(in);
  case Format::Ogg: return makeOggReader(in);
  case Format::Mp4: return makeMp4Reader(in);
  case Format::Caf: return makeCafReader(in);
  case Format::Flv: return makeFlvReader(in);
  case Format::RealMedia: return makeRealMediaReader(in);
  case Format::Oma: return makeOmaReader(in);
  case Format::Midi: return makeMidiReader(in);
  }
  return nullptr;
}

}  // namespace

std::string_view nameOf(Format format)
{
  switch(format) {
  case Format::Matroska: return "Matroska";
  case Format::Wave: return "WAV";
  case Format::Avi: return "AVI";
  case Format::Asf: return "ASF";
  case Format::Ogg: return "Ogg";
  case Format::Mp4: return "MP4";
  case Format::Caf: return "CAF";
  case Format::Flv: return "FLV";
  case Format::RealMedia: return "RealMedia";
  case Format::Oma: return "OpenMG audio";
  case Format::Midi: return "MIDI";
  case Format::Wave64: return "Wave64";
  case Format::RiffMidi: return "RIFF MIDI";
  case Format::Tak: return "TAK";
  case Format::TwinVq: return "TwinVQ";
  case Format::Gym: return "GYM";
  case Format::Vgm: return "VGM";
  }
  return "";
}

std::optional<Format> detectFormat(Source &source)
{
  Options options;
  options.readSize = MAGIC_SIZE;
  Reader in(source, options);
  const auto format = formatIn(in);
  return format == Format::Vgm && !isVgm(in) ? std::nullopt : format;
}

class MediaFile::Implementation {
public:
  Implementation(std::unique_ptr<Source> owned, Source &source, const Options &options) :
    owned_(std::move(owned)), in(source, options) {}

  /// The file of \p source, which \p owned is unless it belongs to somebody else, or nothing if the library does not read it.
  static std::optional<MediaFile> open(std::unique_ptr<Source> owned, Source &source, const Options &options)
  {
    auto implementation = std::make_unique<Implementation>(std::move(owned), source, options);
    if(!implementation->read())
      return std::nullopt;
    return MediaFile(std::move(implementation));
  }

  /// Looks for the next picture. Returns false after the last one.
  bool findPicture()
  {
    if(!allPicturesFound_) {
      if(auto picture = reader->nextPicture()) {
        pictures.push_back(std::move(*picture));
        return true;
      }
      allPicturesFound_ = true;
    }
    return false;
  }

private:
  /// Finds out the format and reads the tags. Returns whether that is one the library reads.
  bool read()
  {
    const auto found = formatIn(in);
    if(!found)
      return false;
    format = *found;
    reader = makeReader(format, in);
    if(!reader || !reader->read())
      return false;
    tags = Tags(reader->takeTags());
    return true;
  }

  // The source, unless it belongs to somebody else. The reader below refers to it.
  std::unique_ptr<Source> owned_;
  bool allPicturesFound_ = false;

public:
  Reader in;
  Format format = Format::Matroska;
  std::unique_ptr<FormatReader> reader;
  Tags tags;
  std::vector<Picture> pictures;
};

MediaFile::MediaFile(std::unique_ptr<Implementation> implementation) : implementation_(std::move(implementation)) {}
MediaFile::~MediaFile() = default;
MediaFile::MediaFile(MediaFile &&) noexcept = default;
MediaFile &MediaFile::operator=(MediaFile &&) noexcept = default;

std::optional<MediaFile> MediaFile::open(Source &source, const Options &options)
{
  return Implementation::open(nullptr, source, options);
}

std::optional<MediaFile> MediaFile::open(std::unique_ptr<Source> source, const Options &options)
{
  Source &file = *source;
  return Implementation::open(std::move(source), file, options);
}

std::optional<MediaFile> MediaFile::open(const std::filesystem::path &path, const Options &options)
{
  return open(std::make_unique<FileSource>(path), options);
}

Format MediaFile::format() const
{
  return implementation_->format;
}

const Tags &MediaFile::tags() const
{
  return implementation_->tags;
}

std::optional<std::chrono::milliseconds> MediaFile::duration() const
{
  return implementation_->reader->duration();
}

const std::vector<Picture> &MediaFile::pictures()
{
  while(implementation_->findPicture()) {}
  return implementation_->pictures;
}

const Picture *MediaFile::cover(std::uint64_t maxSize)
{
  std::vector<Picture> &pictures = implementation_->pictures;
  std::optional<std::size_t> best;
  for(std::size_t i = 0; i < pictures.size() || implementation_->findPicture(); ++i) {
    const Picture &picture = pictures[i];
    if(picture.size > maxSize)
      continue;
    if(!best || PictureAccess::rank(picture) < PictureAccess::rank(pictures[*best]))
      best = i;
    // Nothing can be better than a front cover.
    if(PictureAccess::rank(picture) == PictureAccess::FRONT_COVER)
      break;
  }
  return best ? &pictures[*best] : nullptr;
}

std::vector<std::uint8_t> MediaFile::readPicture(const Picture &picture)
{
  if(const auto &data = PictureAccess::data(picture))
    return *data;
  if(picture.size > std::numeric_limits<std::size_t>::max())
    return {};
  return implementation_->in.readOnce(PictureAccess::offset(picture), static_cast<std::size_t>(picture.size)).value_or(Bytes());
}

bool MediaFile::isComplete() const
{
  return implementation_->in.isComplete();
}

}  // namespace tagcomp
