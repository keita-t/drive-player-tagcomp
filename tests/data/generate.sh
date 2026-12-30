#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-only
#
# Writes the sample files next to this script with FFmpeg: one second of a tone and of a test pattern in each container, with the
# tags that FFmpeg can write there. They show that the library reads what a real writer has put into a file, while the other tests
# put their files together byte by byte. The files are committed, so this only has to run to add or change one.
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

ls -l "$out"
