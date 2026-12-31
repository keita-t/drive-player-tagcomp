// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_VQF_H
#define TAGCOMP_TESTS_SUPPORT_VQF_H

#include <cstdint>
#include <string>

#include "support/bytes.h"

/// TwinVQ files, chunk by chunk.
namespace build::vqf {

inline Data chunk(const std::string &name, const Data &data) { return name + be32(data.size()) + data; }

/// One channel of \p kilobits per second.
inline Data format(std::uint32_t kilobits) { return chunk("COMM", be32(0) + be32(kilobits) + be32(22) + be32(0)); }
inline Data size(std::uint32_t size) { return chunk("DSIZ", be32(size)); }

inline Data file(const Data &chunks, std::size_t mediaSize = 10000) { return "TWIN97012000" + be32(chunks.size()) + chunks + "DATA" + media(mediaSize); }

}  // namespace build::vqf

#endif
