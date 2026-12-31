// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_SAMPLES_H
#define TAGCOMP_TESTS_SUPPORT_SAMPLES_H

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "support/bytes.h"

/// The files of tests/data, most of which FFmpeg has written. The environment variable TAGCOMP_TEST_DATA says where they are when the tests
/// run on another machine than they were built on.
namespace samples {

inline std::filesystem::path fromUtf8(const std::string &path)
{
#ifdef __cpp_char8_t
  return std::u8string(path.begin(), path.end());
#else
  return std::filesystem::u8path(path);
#endif
}

inline std::filesystem::path path(const std::string &name)
{
  const char *moved = std::getenv("TAGCOMP_TEST_DATA");
  return fromUtf8(moved ? moved : TAGCOMP_TEST_DATA) / name;
}

inline build::Data read(const std::string &name)
{
  std::ifstream in(path(name), std::ios::binary);
  if(!in)
    throw std::runtime_error("there is no " + name);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace samples

#endif
