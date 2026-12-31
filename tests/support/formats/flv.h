// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_FLV_H
#define TAGCOMP_TESTS_SUPPORT_FLV_H

#include <string>
#include <vector>

#include "support/bytes.h"

/// Flash Video files, tag by tag, and values of AMF 0.
namespace build::flv {

inline Data file(const std::vector<Data> &tags)
{
  Data out = "FLV" + bytes({1, 5}) + be32(9) + be32(0);
  for(const Data &tag : tags)
    out += tag + be32(tag.size());
  return out;
}

inline Data tag(unsigned type, const Data &data) { return byte(type) + be24(data.size()) + zeros(7) + data; }

inline Data number(double value) { return zeros(1) + be64(bitsOf(value)); }
inline Data boolean(bool value) { return bytes({1, value ? 1U : 0U}); }
inline Data string(const std::string &value) { return byte(2) + be16(value.size()) + value; }

inline Data strictArray(const std::vector<Data> &values)
{
  Data out = byte(0x0A) + be32(values.size());
  for(const Data &value : values)
    out += value;
  return out;
}

inline Data properties(const Pairs &values)
{
  Data out;
  for(const auto &[name, value] : values)
    out += be16(name.size()) + name + value;
  return out + bytes({0, 0, 9});
}

inline Data object(const Pairs &values) { return byte(3) + properties(values); }
inline Data array(const Pairs &values) { return byte(8) + be32(values.size()) + properties(values); }
inline Data onMetaData(const Data &value) { return tag(18, string("onMetaData") + value); }

}  // namespace build::flv

#endif
