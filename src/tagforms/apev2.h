// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_APEV2_H
#define TAGCOMP_SRC_APEV2_H

#include <deque>

#include "core/picture.h"
#include "core/reader.h"
#include "core/tagblock.h"

namespace tagcomp::apev2 {

/// Reads the APE tag at the end of the file, which only an ID3v1 tag can follow. Its values go to \p block and its pictures to
/// \p pictures, without reading an image.
void readAtEnd(Reader &in, TagBlock &block, std::deque<Picture> &pictures);

}  // namespace tagcomp::apev2

#endif
