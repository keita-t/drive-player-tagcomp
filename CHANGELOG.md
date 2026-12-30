# Changelog

The versions follow [Semantic Versioning](https://semver.org). The interface is what the headers in `include/tagcomp` declare.

## Unreleased

- The command no longer replaces a file it reads when `--cover` names it, does not empty the file for the cover when that cannot be
  read, and notices when a disk is full
- An MP4 file with an index for every segment has no length, instead of that of its first segment. All indexes before the first
  segment count, instead of the first one, and there is no length when a track has none
- An MP4 file whose first part is not a fragment, as FFmpeg writes it with `-movflags frag_keyframe` alone, has no length, instead of
  that of its first part
- A MIDI file has no length when the source fails between two tracks, and a compressed WAV file has none when it fails at the number
  of samples
- `Options::maxTextSize` counts for unsynchronised ID3v2 tags, for MIDI files, for the names of ASF attributes and for all streams of
  an Ogg file together as well
- The names of all tags of a file take no more than 1 MiB. A small file with one long name for thousands of values could take gigabytes
- A string of QuickTime's user data that starts with "data" is read
- The documentation says that `readPicture()` can ask a source for the same bytes again

## 1.0.0

The first version. It reads the tags, the pictures and the length of these files, and never writes to one:

- Matroska and WebM
- MP4, M4A, QuickTime and 3GPP
- WAV with its long forms, and AVI
- ASF, the container of WMA and WMV
- Ogg with Theora, Ogg Media, Vorbis, Opus, FLAC or Speex
- Core Audio Format, Flash Video, RealMedia, OpenMG audio and Standard MIDI Files

The files can be on the disk, in memory or behind a source of your own. The command `tagcomp` prints what the library finds.
