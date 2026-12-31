// SPDX-License-Identifier: Apache-2.0
#include <tagcomp/tags.h>

#include <algorithm>
#include <utility>

#include "core/text.h"

namespace tagcomp {

std::string_view nameOf(TagForm form)
{
  switch(form) {
  case TagForm::MatroskaTags: return "Matroska tags";
  case TagForm::MatroskaInfo: return "Matroska segment information";
  case TagForm::RiffInfo: return "RIFF INFO list";
  case TagForm::Id3v2: return "ID3v2 tag";
  case TagForm::AsfContentDescription: return "ASF content description";
  case TagForm::AsfAttributes: return "ASF attributes";
  case TagForm::AsfFileProperties: return "ASF file properties";
  case TagForm::VorbisComment: return "Vorbis comment";
  case TagForm::ItunesItems: return "iTunes item list";
  case TagForm::QuickTimeMetadata: return "QuickTime metadata";
  case TagForm::QuickTimeUserData: return "QuickTime user data";
  case TagForm::ThreeGppAssets: return "3GPP asset information";
  case TagForm::Mp4MovieHeader: return "MP4 movie header";
  case TagForm::CafInformation: return "CAF information";
  case TagForm::FlvMetadata: return "FLV metadata";
  case TagForm::RealMediaContent: return "RealMedia content description";
  case TagForm::MidiEvents: return "MIDI events";
  case TagForm::Wave64Summary: return "Wave64 summary list";
  case TagForm::Apev2: return "APEv2";
  case TagForm::VqfChunks: return "TwinVQ header";
  case TagForm::GymHeader: return "GYM header";
  case TagForm::Gd3: return "GD3";
  }
  return "";
}

Tags::Tags(std::vector<Tag> tags) : tags_(std::move(tags))
{
  std::stable_sort(tags_.begin(), tags_.end(), [](const Tag &a, const Tag &b) { return a.precedence < b.precedence; });
}

const Tag *Tags::find(std::string_view name) const
{
  const auto found = std::find_if(tags_.begin(), tags_.end(), [&](const Tag &tag) {
    return equalsIgnoringCase(tag.name, name);
  });
  return found == tags_.end() || name.empty() ? nullptr : &*found;
}

std::string Tags::text(std::string_view name) const
{
  const Tag *tag = find(name);
  return tag ? tag->value : std::string();
}

std::vector<std::string> Tags::values(std::string_view name) const
{
  std::vector<std::string> result;
  if(const Tag *best = find(name)) {
    for(const Tag &tag : tags_) {
      if(tag.precedence == best->precedence && equalsIgnoringCase(tag.name, name))
        result.push_back(tag.value);
    }
  }
  return result;
}

std::optional<int> Tags::number(std::string_view name) const
{
  for(const Tag &tag : tags_) {
    if(!name.empty() && equalsIgnoringCase(tag.name, name)) {
      if(const auto number = leadingNumber(tag.value))
        return number;
    }
  }
  return std::nullopt;
}

std::optional<int> Tags::year() const
{
  for(const Tag &tag : tags_) {
    if(tag.name == "DATE" || tag.name == "RELEASEDATE") {
      if(const auto year = firstYear(tag.value))
        return year;
    }
  }
  return std::nullopt;
}

}  // namespace tagcomp
