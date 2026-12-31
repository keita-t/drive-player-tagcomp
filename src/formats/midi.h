// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_MIDI_H
#define TAGCOMP_SRC_MIDI_H

#include <cstdint>
#include <optional>

#include "core/reader.h"
#include "core/tagblock.h"

namespace tagcomp {

/// Reads the Standard MIDI File that is at \p offset and ends at \p end, which can be a part of another file. The texts of its first
/// track go to \p block. Returns how many milliseconds it plays, 0 if that cannot be told, or nothing if there is no such file.
std::optional<double> readMidi(Reader &in, std::uint64_t offset, std::uint64_t end, TagBlock &block);

}  // namespace tagcomp

#endif
