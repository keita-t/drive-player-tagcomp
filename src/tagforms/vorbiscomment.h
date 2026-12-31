// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_VORBISCOMMENT_H
#define TAGCOMP_SRC_VORBISCOMMENT_H

#include <deque>

#include "core/picture.h"
#include "core/reader.h"
#include "core/tagblock.h"

namespace tagcomp {

/// Reads a Vorbis comment, which \p comment starts with, after the signature of the codec it is in. Its values go to \p block
/// and its pictures to \p pictures. Of one that was cut off, the fields that are whole are read.
void readVorbisComment(ByteView comment, TagBlock &block, std::deque<Picture> &pictures);

}  // namespace tagcomp

#endif
