// SPDX-License-Identifier: LGPL-2.1-only
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "support/promises.h"

namespace {

void check(const std::string &broken)
{
  if(!broken.empty()) {
    std::fprintf(stderr, "Broken promise: %s\n", broken.c_str());
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
  const std::string_view bytes(reinterpret_cast<const char *>(data), size);
  check(promises::broken(bytes));
  // Small reads, of which some are refused, take other ways through the library.
  tagcomp::Options options;
  options.readSize = 30;
  options.maxTextSize = 500;
  check(promises::broken(bytes, options));
  check(promises::broken(bytes, options, size % 20));
  return 0;
}
