// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_VGM_H
#define TAGCOMP_SRC_VGM_H

#include "core/reader.h"

namespace tagcomp {

/// Whether the file is a VGM file, by itself or compressed with gzip.
bool isVgm(Reader &in);

}  // namespace tagcomp

#endif
