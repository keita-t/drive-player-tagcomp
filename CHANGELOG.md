# Changelog

The versions follow [Semantic Versioning](https://semver.org). The interface is what the headers in `include/tagcomp` declare.

## 1.0.0

The first version. It reads the tags, the pictures and the length of these files, and never writes to one:

- Matroska and WebM
- MP4, M4A, QuickTime and 3GPP
- WAV with its long forms, and AVI
- ASF, the container of WMA and WMV
- Ogg with Theora, Ogg Media, Vorbis, Opus, FLAC or Speex
- Core Audio Format, Flash Video, RealMedia, OpenMG audio and Standard MIDI Files

The files can be on the disk, in memory or behind a source of your own. The command `tagcomp` prints what the library finds.
