// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_ID3V2_H
#define TAGCOMP_SRC_ID3V2_H

#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>

#include "core/picture.h"
#include "core/reader.h"
#include "core/tagblock.h"

namespace tagcomp::id3v2 {

constexpr std::size_t HEADER_SIZE = 10;

/// The size of the whole tag - header, frames and footer - that starts with \p header, or nothing if it
/// is not the header of an ID3v2 tag. \p magic is what such a header starts with, which other formats
/// have changed when they adopted the tag.
std::optional<std::uint64_t> sizeOf(ByteView header, std::string_view magic = "ID3");

/// Reads the tag at \p offset, of which no more than \p available bytes are there. Its values go to
/// \p block and its pictures to \p pictures, without reading an image. Returns false if there is no tag
/// or none of a version this knows (2.2, 2.3 and 2.4).
bool read(Reader &in, std::uint64_t offset, std::uint64_t available, TagBlock &block, std::deque<Picture> &pictures,
          std::string_view magic = "ID3");

}  // namespace tagcomp::id3v2

#endif
