# tagcomp

[![Build](https://github.com/keita-t/drive-player-tagcomp/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/keita-t/drive-player-tagcomp/actions/workflows/build.yml?query=branch%3Amain)
[![Coverage](https://codecov.io/github/keita-t/drive-player-tagcomp/graph/badge.svg?branch=main)](https://app.codecov.io/github/keita-t/drive-player-tagcomp)
[![Release](https://img.shields.io/github/v/release/keita-t/drive-player-tagcomp)](https://github.com/keita-t/drive-player-tagcomp/releases/latest)
[![License](https://img.shields.io/github/license/keita-t/drive-player-tagcomp)](LICENSE)

English | [日本語](README.ja.md)

A C++17 library that reads the tags, the pictures and the length of media files, above all in formats that few libraries
support. It needs nothing but the standard library, and reads files wherever they are: on the disk, in memory, or behind any
source of bytes you write a class for.

```cpp
#include <iostream>
#include <tagcomp/tagcomp.h>

int main()
{
  auto file = tagcomp::MediaFile::open("concert.mkv");
  if(!file)
    return 1;  // no format the library reads

  const tagcomp::Tags &tags = file->tags();
  std::cout << tags.text("TITLE") << " by " << tags.text("ARTIST") << '\n';
  if(const auto year = tags.year())
    std::cout << "from " << *year << '\n';
  if(const auto length = file->duration())
    std::cout << length->count() / 1000 << " seconds\n";
  if(const tagcomp::Picture *cover = file->cover()) {
    const std::vector<std::uint8_t> image = file->readPicture(*cover);
    std::cout << cover->mimeType << ", " << image.size() << " bytes\n";
  }
}
```

The library only reads. It has no function that writes to a file.

## What it reads

| Format | Tags | Pictures | Length |
|---|---|---|---|
| Matroska, WebM | Tags at every level, the title and date of the segment | Attached images | Segment information |
| MP4, M4A, QuickTime, 3GPP | iTunes item list, QuickTime metadata and user data, 3GPP assets, ID3v2 | `covr` items, ID3v2 | Movie header, unless the file is fragmented |
| WAV, RF64, BW64 | ID3v2, `INFO` list | ID3v2 | Size of the audio |
| Wave64 (W64) | ID3v2, `INFO` list, summary list | ID3v2 | Size of the audio |
| AVI | `INFO` list | | Video stream |
| ASF (WMA, WMV) | Content description, attributes of the file | `WM/Picture` | File properties |
| Ogg with Theora, Ogg Media, Vorbis, Opus, FLAC or Speex | Vorbis comments of every stream | `METADATA_BLOCK_PICTURE` | Last page of each stream |
| Core Audio Format | Information chunk | | Packet table or size of the audio |
| Flash Video | `onMetaData` | | `onMetaData` |
| RealMedia | Content description | | File properties |
| OpenMG audio (OMA) | ID3v2 | ID3v2 | Size of the audio |
| TAK | APEv2 | APEv2 | Stream information |
| TwinVQ (VQF) | Chunks of the header | | Size of the audio |
| Standard MIDI File | Name, copyright and text of the first track | | Events and changes of the tempo |
| MIDI in RIFF (RMI) | `INFO` list, those of the MIDI file | | That of the MIDI file |
| VGM, VGZ | GD3 | | Number of samples |
| GYM with a header | Texts of the header | | Events |

The format is recognised by the first bytes of a file, never by its name; `tagcomp::detectFormat()` tells it without
reading more. Only a VGZ file takes about 1 KiB, and 4 KiB at most, because any file can be inside one that gzip has compressed.

Of music for consoles, the name of the game is the `ALBUM`. A GD3 tag has names twice, in English and as they were
originally; `text()` gives the English one, or the other if it is alone, and both are in the list.

## Tags

A `Tag` says what a value means and where it comes from:

| Member | Example | |
|---|---|---|
| `name` | `ALBUMARTIST` | The meaning, in the names Vorbis comments and TagLib use. Empty if the library does not know it |
| `value` | `Various Artists` | Always UTF-8 and never empty |
| `form` | `TagForm::AsfAttributes` | The kind of tag |
| `nativeName` | `WM/AlbumArtist` | The name the file uses |
| `language` | `jpn` | If the file states one |
| `precedence` | `100` | How the value ranks among others of the same name, the lowest number first |

`Tags` can be used in two ways. Iterate over it to see everything a file says, including what the library has no name
for. Or look a name up: a file can state its title in an iTunes item list and in QuickTime's user data, and `text()`,
`values()`, `number()` and `year()` give the one that counts. Names are compared without case.

The common names are `TITLE`, `ARTIST`, `ALBUM`, `ALBUMARTIST`, `GENRE`, `DATE`, `TRACKNUMBER`, `DISCNUMBER`, `COMPOSER`,
`COMMENT`, `DESCRIPTION`, `COPYRIGHT` and `LYRICS`. The time a program states for the creation of a file is
`CREATIONTIME` and does not count as the date of the work. In formats where writers choose the names themselves, a name
the library does not know is kept as it is, in upper case.

## Files that are not on the disk

Derive from `Source` to read an HTTP resource, an entry of an archive or a content provider:

```cpp
class HttpSource final : public tagcomp::Source {
public:
  std::uint64_t size() override { return size_; }

  bool read(std::uint64_t offset, void *buffer, std::size_t length) override
  {
    return get(url_, "bytes=" + std::to_string(offset) + '-' + std::to_string(offset + length - 1), buffer, length);
  }
  // ...
};

HttpSource source(url);
auto file = tagcomp::MediaFile::open(source);
```

The source has to outlive the file, unless `open()` gets it as a `std::unique_ptr`: then the file keeps it.

The library is made for slow sources. It skips the media, joins small reads into ones of `Options::readSize` (64 KiB),
never asks for the same byte twice, and looks for pictures only when you ask for them. Images are not kept: `readPicture()`
can read the same one again each time you call it. A typical file takes one to five reads. MIDI and GYM files are read whole,
because that is the only way to know their length, and VGZ files up to their tag, which is mostly at the end. A source can also give up:
once `read()` has returned false, it is not asked again, `isComplete()` is false, and everything found by then is there.
Only the length can be wrong in that case.

## Files that are damaged

A structure that is damaged, or has tags and is larger than `Options::maxTagSize`, is left out, and the rest of the file is
still read. All walks through a file are bounded, so one that consists of empty structures ends early. Every change is run
through a fuzzer with the sanitizers of Clang; the tests check the same promises with cut off and altered files.

The tags of an Ogg file do not say how large they are, and have the pictures inside. There, `Options::maxTagSize` is how much of
the beginning of the file is read, and what does not fit is left out. The default of 1 MiB has room for a picture of about
780 kB. A larger value finds larger pictures, 4 MiB those of up to about 3.1 MB, at the price of longer reads for the files that
have them.

## What it leaves out

- Tags that describe a part of a file, such as a track or a chapter of a Matroska file
- Properties of the audio and video, such as the sample rate
- The length of a fragmented MP4 file. What such a file states can be the length of a part of it
- Compressed and encrypted frames of an ID3v2 tag
- GYM files without a header, which have no tags and cannot be told from other files
- Text in a code page the file does not name. Where a format leaves the encoding open, text is UTF-8 or else Latin-1
- FLAC, MP3 and other files that are not in one of the containers above. [TagLib](https://taglib.org) reads those, and
  its property names are the ones used here, so that the two can be used side by side. tagcomp is not a part of TagLib and
  contains none of its code

## Using it

With CMake, as a part of your build:

```cmake
include(FetchContent)
FetchContent_Declare(tagcomp GIT_REPOSITORY https://github.com/keita-t/drive-player-tagcomp GIT_TAG <tag or commit>)
FetchContent_MakeAvailable(tagcomp)
target_link_libraries(your-program PRIVATE tagcomp::tagcomp)
```

An installed library is found by `find_package(tagcomp)` and by `pkg-config tagcomp`. To build, test and install it:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
cmake --install build --prefix /usr/local
```

| Option | Default | |
|---|---|---|
| `BUILD_SHARED_LIBS` | `OFF` | Build a shared library |
| `TAGCOMP_BUILD_TOOLS` | on its own | Build the command `tagcomp` |
| `TAGCOMP_BUILD_TESTS` | on its own | Build the tests, which download GoogleTest unless it is installed |
| `TAGCOMP_BUILD_FUZZER` | `OFF` | Build the fuzzer; see [`fuzz/CMakeLists.txt`](fuzz/CMakeLists.txt) |
| `TAGCOMP_INSTALL` | on its own | Generate the install rules |

"On its own" means that the option is on unless the library is a part of another build. The tests run on Linux with GCC 9
and later and with Clang, on Windows with Visual Studio and, as long as GitHub has a Mac to spare, on macOS. That includes
processors with 32 and 64 bits and of either byte order. The library is also built for all ABIs of Android.

The command prints what the library finds, and which parts of the file that took:

```console
$ tagcomp --reads tests/data/sample.m4a
```

## License

tagcomp is licensed under the [Apache License, version 2.0](LICENSE). It was written for the app DrivePlayer, which this
repository is named after.
