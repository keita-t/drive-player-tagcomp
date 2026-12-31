// SPDX-License-Identifier: Apache-2.0
#include "core/picture.h"

#include "core/text.h"

namespace tagcomp {

std::string imageType(std::string_view stated)
{
  std::string type = trimmed(stated);
  for(char &c : type) {
    if(c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  }
  if(type.empty() || type == "image/")
    return {};
  if(type.find('/') == std::string::npos)
    type.insert(0, "image/");
  return type == "image/jpg" ? "image/jpeg" : type;
}

PictureType pictureType(std::uint32_t stated)
{
  constexpr auto LAST = static_cast<std::uint32_t>(PictureType::PublisherLogo);
  return stated <= LAST ? static_cast<PictureType>(stated) : PictureType::Other;
}

}  // namespace tagcomp
