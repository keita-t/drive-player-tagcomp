// SPDX-License-Identifier: Apache-2.0
#include "core/names.h"

#include "core/text.h"

namespace tagcomp {

namespace {

// Other words for a name. The names on the left are what FFmpeg, foobar2000, Apple's CAF specification and others
// write; a value under the name itself is preferred to one under any of them.
constexpr CodedName OTHER_WORDS[] = {
  {"ALBUM ARTIST", "ALBUMARTIST", 1},
  {"ALBUM_ARTIST", "ALBUMARTIST", 1},
  {"AUTHOR", "ARTIST", 1},
  {"COMMENTS", "COMMENT", 1},
  {"CREATIONDATE", "CREATIONTIME", 1},
  {"CREATION_TIME", "CREATIONTIME", 1},
  {"DISC", "DISCNUMBER", 1},
  {"DISC NUMBER", "DISCNUMBER", 1},
  {"ENCODING APPLICATION", "ENCODING", 1},
  {"KEY SIGNATURE", "INITIALKEY", 1},
  {"RECORDED DATE", "DATE", 2},
  {"SOURCE ENCODER", "ENCODEDBY", 1},
  {"TEMPO", "BPM", 1},
  {"TRACK", "TRACKNUMBER", 1},
  {"TRACK NUMBER", "TRACKNUMBER", 1},
  {"TRACKNUM", "TRACKNUMBER", 1},
  {"YEAR", "DATE", 1},
};

// 0 to 79 are the genres of ID3v1, 80 to 147 the ones Winamp added early and every tagger took over, 148 to
// 191 its later additions.
constexpr std::string_view GENRES[] = {
  "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop",
  "Jazz", "Metal", "New Age", "Oldies", "Other", "Pop", "R&B", "Rap",
  "Reggae", "Rock", "Techno", "Industrial", "Alternative", "Ska", "Death Metal", "Pranks",
  "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk", "Fusion", "Trance",
  "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise",
  "Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock",
  "Ethnic", "Gothic", "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream",
  "Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle",
  "Native American", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi",
  "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock",
  "Folk", "Folk Rock", "National Folk", "Swing", "Fast Fusion", "Bebop", "Latin", "Revival",
  "Celtic", "Bluegrass", "Avantgarde", "Gothic Rock", "Progressive Rock", "Psychedelic Rock", "Symphonic Rock", "Slow Rock",
  "Big Band", "Chorus", "Easy Listening", "Acoustic", "Humour", "Speech", "Chanson", "Opera",
  "Chamber Music", "Sonata", "Symphony", "Booty Bass", "Primus", "Porn Groove", "Satire", "Slow Jam",
  "Club", "Tango", "Samba", "Folklore", "Ballad", "Power Ballad", "Rhythmic Soul", "Freestyle",
  "Duet", "Punk Rock", "Drum Solo", "A Cappella", "Euro-House", "Dance Hall", "Goa", "Drum & Bass",
  "Club-House", "Hardcore Techno", "Terror", "Indie", "Britpop", "Worldbeat", "Polsk Punk", "Beat",
  "Christian Gangsta Rap", "Heavy Metal", "Black Metal", "Crossover", "Contemporary Christian", "Christian Rock", "Merengue", "Salsa",
  "Thrash Metal", "Anime", "Jpop", "Synthpop",
  "Abstract", "Art Rock", "Baroque", "Bhangra", "Big Beat", "Breakbeat", "Chillout", "Downtempo",
  "Dub", "EBM", "Eclectic", "Electro", "Electroclash", "Emo", "Experimental", "Garage",
  "Global", "IDM", "Illbient", "Industro-Goth", "Jam Band", "Krautrock", "Leftfield", "Lounge",
  "Math Rock", "New Romantic", "Nu-Breakz", "Post-Punk", "Post-Rock", "Psytrance", "Shoegaze", "Space Rock",
  "Trop Rock", "World Music", "Neoclassical", "Audiobook", "Audio Theatre", "Neue Deutsche Welle", "Podcast", "Indie Rock",
  "G-Funk", "Dubstep", "Garage Rock", "Psybient",
};

static_assert(sizeof GENRES / sizeof GENRES[0] == 192);

}  // namespace

KnownName freeFormName(std::string_view nativeName)
{
  std::string name = upperCase(trimmed(nativeName));
  if(const CodedName *other = findCode(OTHER_WORDS, name))
    return {std::string(other->name), other->preference};
  return {std::move(name), 0};
}

std::string_view id3v1Genre(std::size_t number)
{
  return number < sizeof GENRES / sizeof GENRES[0] ? GENRES[number] : std::string_view();
}

}  // namespace tagcomp
