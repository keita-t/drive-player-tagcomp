// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TAGS_H
#define TAGCOMP_TAGS_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <tagcomp/export.h>

namespace tagcomp {

/// The kinds of tags the library reads. A file can carry several of them side by side.
enum class TagForm {
  MatroskaTags,          ///< Matroska: the simple tags of a \c Tags element
  MatroskaInfo,          ///< Matroska: the segment's own information, such as its title
  RiffInfo,              ///< WAV, Wave64, AVI, RIFF MIDI: a \c LIST / \c INFO chunk
  Id3v2,                 ///< WAV, Wave64, MP4, OMA: an embedded ID3v2 tag
  AsfContentDescription, ///< ASF: the Content Description Object
  AsfAttributes,         ///< ASF: the attributes of the Extended Content Description and Metadata Objects
  AsfFileProperties,     ///< ASF: the File Properties Object
  VorbisComment,         ///< Ogg: the comment header of a stream
  ItunesItems,           ///< MP4: an iTunes item list
  QuickTimeMetadata,     ///< MP4: QuickTime metadata, items named by a \c keys box
  QuickTimeUserData,     ///< MP4: QuickTime user data strings
  ThreeGppAssets,        ///< MP4: 3GPP asset information boxes
  Mp4MovieHeader,        ///< MP4: the movie header
  CafInformation,        ///< CAF: the information chunk
  FlvMetadata,           ///< FLV: the properties of \c onMetaData
  RealMediaContent,      ///< RealMedia: the content description chunk
  MidiEvents,            ///< MIDI, RIFF MIDI: text events
  Wave64Summary,         ///< Wave64: the summary list
  Apev2,                 ///< TAK: an APE tag
  VqfChunks,             ///< TwinVQ: the chunks in front of the audio
  GymHeader,             ///< GYM: the texts of the header
  Gd3,                   ///< VGM: a GD3 tag
};

/// A name for \p form that can be shown to a user, such as "iTunes item list".
TAGCOMP_EXPORT std::string_view nameOf(TagForm form);

/// One value of one tag, and where it comes from. All text is UTF-8.
struct Tag {
  /// What the value is, in the names TagLib and Vorbis comments use as well: "TITLE", "ARTIST",
  /// "ALBUMARTIST", "TRACKNUMBER" and so on. Empty for a tag whose meaning the library does not
  /// know, which only nativeName tells then.
  std::string name;

  /// The value, without white space around it. It is never empty.
  std::string value;

  TagForm form = TagForm::MatroskaTags;

  /// The name the file uses: "TIT2", "WM/AlbumTitle", "©nam". A Matroska tag's name follows the
  /// value of its target type when it has one: "50/TITLE".
  std::string nativeName;

  /// The language the file states for the value, as it states it; mostly an ISO 639-2 code. Often empty.
  std::string language;

  /// How the value ranks among others of the same name, the lowest number first. A file can state the
  /// same thing in several places; values() and the other lookups of Tags use the best of them.
  int precedence = 0;
};

/// The tags of a file, those with the best precedence first.
///
/// Iterate over it to see everything the file says, or look a name up to get the answer the file
/// gives, whatever its format is.
class TAGCOMP_EXPORT Tags {
public:
  using const_iterator = std::vector<Tag>::const_iterator;

  Tags() = default;

  /// Puts \p tags in the order of their precedence. Those that share one stay in the order they have.
  explicit Tags(std::vector<Tag> tags);

  const_iterator begin() const { return tags_.begin(); }
  const_iterator end() const { return tags_.end(); }
  std::size_t size() const { return tags_.size(); }
  bool empty() const { return tags_.empty(); }
  const Tag &operator[](std::size_t index) const { return tags_[index]; }

  /// The best tag called \p name, or null if there is none. Names are compared without case.
  const Tag *find(std::string_view name) const;

  /// The best value of \p name, or an empty string.
  std::string text(std::string_view name) const;

  /// All values of \p name that share the best precedence: the two artists of one tag, but not the
  /// spelling of the same artist in another tag of the file.
  std::vector<std::string> values(std::string_view name) const;

  /// The number the best value of \p name starts with that starts with one: 3 for "3" and for "3/12".
  /// Zero counts as no number.
  std::optional<int> number(std::string_view name) const;

  /// The first four digits in a row of the best DATE or RELEASEDATE that has them.
  std::optional<int> year() const;

private:
  std::vector<Tag> tags_;
};

}  // namespace tagcomp

#endif
