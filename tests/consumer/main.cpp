// SPDX-License-Identifier: LGPL-2.1-only
#include <iostream>

#include <tagcomp/tagcomp.h>

int main(int count, char **words)
{
  if(count != 2)
    return 1;
  const auto file = tagcomp::MediaFile::open(words[1]);
  if(!file)
    return 1;
  std::cout << file->tags().text("TITLE") << '\n';
  return 0;
}
