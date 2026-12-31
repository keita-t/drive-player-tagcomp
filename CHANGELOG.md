# Changelog

The versions follow [Semantic Versioning](https://semver.org). The interface is what the headers in `include/tagcomp` declare.

## Unreleased

- More formats are read. `Format` and `TagForm` have new values for them, behind the ones that were there:
  - Wave64 (`.w64`): what is read of a WAV file, and the summary list
  - MIDI files in RIFF (`.rmi`): the tags and the length of the MIDI file, and the `INFO` list
  - TAK (`.tak`): APEv2 tags with their pictures
  - TwinVQ (`.vqf`): the title, the author, the comment and the other texts of the header
  - VGM (`.vgm`, `.vgz`): GD3 tags. The library undoes the compression of gzip itself and still needs nothing but the standard library
  - GYM (`.gym`): the texts of the header
- The length of a compressed RF64 file is right when it has more samples than fit into 32 bits
- `detectFormat()` reads about 1 KiB of a file that gzip has compressed, and 4 KiB at most, to see whether it is a VGM file. For all others
  it takes 16 bytes, as before

## 1.1.2

- Files are read faster, above all Ogg files, long texts and FLV files with an index of their keyframes. That does not change what the
  library finds or what it asks a source for
- The tags of a damaged Ogg file are found when a packet before them, whose beginning is missing, takes more than one page

## 1.1.1

- tagcomp is licensed under the Apache License 2.0 now. The versions 1.0.0 and 1.1.0 remain under the LGPL 2.1

## 1.1.0

- The command no longer replaces a file it reads when `--cover` names it, does not empty the file for the cover when that cannot be
  read, and notices when a disk is full
- A fragmented MP4 file has no length any more. What it states can be the length of its first part, of one segment or of one track
- A MIDI file has no length when the source fails between two tracks, and a compressed WAV file has none when it fails at the number
  of samples
- `Options::maxTextSize` is called `Options::maxTagSize` now, and programs that set it have to be changed. Such a change belongs into a
  new major version. This one is an exception, made because 1.0.0 had only just come out
- `Options::maxTagSize` counts for unsynchronised ID3v2 tags, for MIDI files and for the names of ASF attributes as well. Of an Ogg file,
  it is how much of the beginning is read, pictures included
- The tags of an Ogg file are found whatever the size of its pages is. A picture of 200 kB, as Mutagen writes it, could hide all of them
- The names of all tags of a file take no more than 1 MiB. A small file with one long name for thousands of values could take gigabytes
- A string of QuickTime's user data that starts with "data" is read
- The documentation says that `readPicture()` can ask a source for the same bytes again, and that the length can be wrong when a
  source gives up

## 1.0.0

The first version. It reads the tags, the pictures and the length of these files, and never writes to one:

- Matroska and WebM
- MP4, M4A, QuickTime and 3GPP
- WAV with its long forms, and AVI
- ASF, the container of WMA and WMV
- Ogg with Theora, Ogg Media, Vorbis, Opus, FLAC or Speex
- Core Audio Format, Flash Video, RealMedia, OpenMG audio and Standard MIDI Files

The files can be on the disk, in memory or behind a source of your own. The command `tagcomp` prints what the library finds.
