// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_TESTS_SUPPORT_ID3_H
#define TAGCOMP_TESTS_SUPPORT_ID3_H

#include <string>
#include <string_view>

#include "support/bytes.h"

/// ID3v2 tags of the versions 2.2, 2.3 and 2.4, as other formats embed them.
namespace build::id3 {

enum Encoding { Latin1 = 0, Utf16 = 1, Utf16Be = 2, Utf8 = 3 };

inline Data syncsafe(std::size_t value)
{
  Data out;
  for(int shift = 21; shift >= 0; shift -= 7)
    out += static_cast<char>(value >> shift & 0x7F);
  return out;
}

struct TagOptions {
  unsigned flags = 0;
  Data extendedHeader;
  std::size_t padding = 0;
  bool footer = false;
  std::string magic = "ID3";
};

inline Data tag(int version, const Data &frames, const TagOptions &options = {})
{
  const Data body = options.extendedHeader + frames + zeros(options.padding);
  const Data rest = bytes({static_cast<unsigned>(version), 0, options.flags | (options.footer ? 0x10U : 0U)}) + syncsafe(body.size());
  return options.magic + rest + body + (options.footer ? "3DI" + rest : Data());
}

inline Data frame(int version, const std::string &id, const Data &content, unsigned formatFlags = 0)
{
  if(version == 2)
    return id + be24(content.size()) + content;
  return id + (version == 3 ? be32(content.size()) : syncsafe(content.size())) + bytes({0, formatFlags}) + content;
}

/// \p text in \p encoding. Latin-1 is only right for characters that UTF-8 has in one or two bytes.
inline Data encoded(std::string_view text, Encoding encoding)
{
  switch(encoding) {
  case Utf16: return "\xFE\xFF" + utf16be(text);
  case Utf16Be: return utf16be(text);
  case Utf8: return Data(text);
  case Latin1: break;
  }
  Data out;
  const Data wide = utf16be(text);
  for(std::size_t i = 1; i < wide.size(); i += 2)
    out += wide[i];
  return out;
}

inline Data text(int version, const std::string &id, std::string_view value, Encoding encoding = Utf8)
{
  return frame(version, id, byte(encoding) + encoded(value, encoding));
}

struct PictureOptions {
  std::string mimeType = "image/jpeg";
  std::string description;
  Encoding encoding = Latin1;
  unsigned formatFlags = 0;
};

inline Data pictureContent(int version, int type, const Data &image, const PictureOptions &options = {})
{
  const bool wide = options.encoding == Utf16 || options.encoding == Utf16Be;
  return byte(options.encoding) + (version == 2 ? options.mimeType : options.mimeType + '\0') + byte(static_cast<unsigned>(type)) +
         encoded(options.description, options.encoding) + zeros(wide ? 2 : 1) + image;
}

inline Data picture(int version, int type, const Data &image, PictureOptions options = {})
{
  if(version == 2 && options.mimeType == "image/jpeg")
    options.mimeType = "JPG";
  return frame(version, version == 2 ? "PIC" : "APIC", pictureContent(version, type, image, options), options.formatFlags);
}

/// \p content with a zero after every FF that would otherwise look like the start of an MPEG frame.
inline Data unsynchronised(const Data &content)
{
  Data out;
  for(std::size_t i = 0; i < content.size(); ++i) {
    out += content[i];
    const auto at = [&](std::size_t index) { return static_cast<unsigned char>(content[index]); };
    if(at(i) == 0xFF && (i + 1 == content.size() || at(i + 1) == 0 || at(i + 1) >= 0xE0))
      out += '\0';
  }
  return out;
}

}  // namespace build::id3

#endif
