#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
#
# Writes the sample files next to this script with FFmpeg: one second of a tone and of a test pattern in each container, with the
# tags that FFmpeg can write there. They show that the library reads what a real writer has put into a file, while the other tests
# put their files together byte by byte. The files are committed, so this only has to run to add or change one.
#
# FFmpeg does not write the formats at the end. Those that are simple are put together here. For TAK and TwinVQ, which only have encoders
# of their own, the beginning of a file from https://samples.ffmpeg.org is downloaded, up to where the audio starts.
#
#   tests/data/generate.sh [folder]
set -euo pipefail

out="$(cd "${1:-$(dirname "${BASH_SOURCE[0]}")}" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

run() { ffmpeg -hide_banner -loglevel error -nostdin -y "$@"; }

audio=(-f lavfi -i "sine=frequency=440:sample_rate=8000:duration=1")
video=(-f lavfi -i "testsrc2=size=64x48:rate=10:duration=1")
exact=(-fflags +bitexact -flags:a +bitexact -flags:v +bitexact -map_metadata -1 -threads 1)
tags=(
    -metadata title="Sample title" -metadata artist="Sample artist" -metadata album="Sample album"
    -metadata album_artist="Sample album artist" -metadata genre="Sample genre" -metadata date="2019-08-01"
    -metadata track="3/12" -metadata disc="1/2" -metadata comment="Sample comment" -metadata composer="Sample composer"
    -metadata copyright="Sample copyright"
)

run -f lavfi -i "color=c=green:size=32x32" -frames:v 1 -fflags +bitexact -flags:v +bitexact -q:v 20 "$work/cover.jpg"
cp "$work/cover.jpg" "$out/cover.jpg"

# Matroska: FFmpeg writes the title into the segment's information and everything else flat, without levels.
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a libopus -b:a 16k -ar 16000 -attach "$work/cover.jpg" \
    -metadata:s:t mimetype=image/jpeg -metadata:s:t filename=cover.jpg "$out/sample.mka"
run "${video[@]}" "${exact[@]}" "${tags[@]}" -c:v libvpx -b:v 50k "$out/sample.webm"

# RIFF: an INFO list.
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a pcm_u8 "$out/sample.wav"
run "${video[@]}" "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:v mpeg4 -q:v 20 -c:a libmp3lame -b:a 8k "$out/sample.avi"

# ASF: the attributes of Windows Media, with "date" for the year.
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a wmav2 -b:a 24k "$out/sample.wma"

# Ogg: Vorbis comments in both streams.
run "${video[@]}" "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:v libtheora -q:v 1 -c:a libvorbis -ar 8000 -q:a 0 "$out/sample.ogv"

# MP4 and its relatives: an iTunes item list, QuickTime user data, QuickTime metadata and 3GPP assets.
run "${audio[@]}" -i "$work/cover.jpg" -map 0 -map 1 "${exact[@]}" "${tags[@]}" -metadata creation_time="2020-05-06T07:08:09Z" \
    -c:a aac -b:a 16k -c:v copy -disposition:v attached_pic -f ipod "$out/sample.m4a"
run "${video[@]}" "${exact[@]}" "${tags[@]}" -c:v mpeg4 -q:v 20 -f mp4 "$out/sample.mp4"
run "${video[@]}" "${exact[@]}" "${tags[@]}" -c:v mpeg4 -q:v 20 -f mov "$out/sample.mov"
run "${video[@]}" "${exact[@]}" "${tags[@]}" -c:v mpeg4 -q:v 20 -movflags use_metadata_tags -f mov "$out/sample-keys.mov"
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a libopencore_amrnb -b:a 4.75k -f 3gp "$out/sample.3gp"
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a aac -b:a 16k -movflags frag_keyframe+empty_moov+dash+global_sidx \
    -frag_duration 250000 -f mp4 "$out/sample-fragmented.m4a"

# The Core Audio Format, Flash Video and RealMedia.
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a alac "$out/sample.caf"
run "${video[@]}" "${exact[@]}" "${tags[@]}" -c:v flv -q:v 20 "$out/sample.flv"
run "${video[@]}" "${exact[@]}" "${tags[@]}" -c:v rv10 -s 176x144 -q:v 31 "$out/sample.rm"

# Wave64: no tags, because FFmpeg only reads them there.
run "${audio[@]}" "${exact[@]}" -c:a pcm_u8 "$out/sample.w64"

number() { # <byte order: le or be> <bytes> <value>
    local i bytes=
    for ((i = 0; i < $2; ++i)); do
        case $1 in
            le) bytes+="\\x$(printf %02x $(($3 >> 8 * i & 255)))" ;;
            be) bytes="\\x$(printf %02x $(($3 >> 8 * i & 255)))$bytes" ;;
        esac
    done
    printf %b "$bytes"
}
size() { wc -c <"$1"; }
zeros() { head -c "$1" /dev/zero; }

# A MIDI file in RIFF, with an INFO list: two quarters of half a second.
riff() { # <name> <file>
    printf %s "$1"
    number le 4 "$(size "$2")"
    cat "$2"
    zeros $(($(size "$2") % 2))
}
printf '\0\377\003\014Sample track\0\377\121\003\007\241\040\0\220\105\144\201\100\200\105\0\0\377\057\0' >"$work/track"
{ printf 'MThd\0\0\0\006\0\0\0\001\0\140MTrk'; number be 4 "$(size "$work/track")"; cat "$work/track"; } >"$work/midi"
printf INFO >"$work/info"
for field in "INAM=Sample title" "IART=Sample artist" "IPRD=Sample album" "IGNR=Sample genre" "ICRD=2019-08-01" "ICMT=Sample comment"; do
    printf '%s\0' "${field#*=}" >"$work/field"
    riff "${field%%=*}" "$work/field" >>"$work/info"
done
{ printf RMID; riff data "$work/midi"; riff LIST "$work/info"; } >"$work/rmid"
riff RIFF "$work/rmid" >"$out/sample.rmi"

# GYM: a header and 60 pictures.
text() { printf %s "$1"; zeros $(($2 - ${#1})); }
{
    printf GYMX
    for value in "Sample title" "Sample album" "Sample copyright" "Sample emulator" "Sample dumper"; do text "$value" 32; done
    text "Sample comment" 256
    zeros 8
    for ((i = 0; i < 60; ++i)); do printf '\001\050\0\003\237\0'; done
} >"$out/sample.gym"

# VGM: a header, a log and a GD3 tag, and all of it compressed by gzip.
printf '%s\0' "Sample title" "サンプル曲" "Sample album" "サンプルゲーム" "Sample system" "" "Sample artist" "サンプル作者" "2019/08/01" "Sample converter" "Sample comment" |
    iconv -f UTF-8 -t UTF-16LE >"$work/strings"
for ((i = 0; i < 400; ++i)); do printf %b "\\x52\\x$(printf %02x $((48 + i * 7 % 112)))\\x$(printf %02x $((i * i % 251)))"; done >"$work/log"
{
    printf 'Vgm '
    number le 4 $((60 + $(size "$work/log") + 12 + $(size "$work/strings")))
    number le 4 $((0x150))
    zeros 8
    number le 4 $((64 - 0x14 + $(size "$work/log")))
    number le 4 44100
    zeros 36
    cat "$work/log"
    printf 'Gd3 '
    number le 4 $((0x100))
    number le 4 "$(size "$work/strings")"
    cat "$work/strings"
} >"$out/sample.vgm"
gzip -9n <"$out/sample.vgm" >"$out/sample.vgz"

# TAK: the header of a real file, zeros in place of its audio, and an APE tag that FFmpeg has written to another file.
start() { curl -fsS --range "0-$(($2 - 1))" "https://samples.ffmpeg.org/$1"; }
run "${audio[@]}" "${exact[@]}" "${tags[@]}" -c:a tta "$work/tagged.tta"
tag=$(($(tail -c 20 "$work/tagged.tta" | od -An -tu4 -N4) + 32))
{ start A-codecs/tak/lostchord-tak_2_2_0.tak 108; zeros 2000; tail -c $tag "$work/tagged.tta"; } >"$out/sample.tak"

# TwinVQ: the header of a real file, with its tags, and zeros in place of one second of its audio.
{ start vqf/achterba.vqf 171; zeros 2500; } >"$out/sample.vqf"

ls -l "$out"
