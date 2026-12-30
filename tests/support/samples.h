// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_TESTS_SUPPORT_SAMPLES_H
#define TAGCOMP_TESTS_SUPPORT_SAMPLES_H

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "bytes.h"

/// The files of tests/data, which FFmpeg has written.
namespace samples {

inline std::filesystem::path fromUtf8(const std::string &path)
{
#ifdef __cpp_char8_t
  return std::u8string(path.begin(), path.end());
#else
  return std::filesystem::u8path(path);
#endif
}

inline std::filesystem::path path(const std::string &name) { return fromUtf8(TAGCOMP_TEST_DATA) / name; }

inline build::Data read(const std::string &name)
{
  std::ifstream in(path(name), std::ios::binary);
  if(!in)
    throw std::runtime_error("there is no " + name);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace samples

#endif
