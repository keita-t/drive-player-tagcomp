// SPDX-License-Identifier: Apache-2.0
#include "vorbiscomment.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "text.h"

namespace tagcomp {

namespace {

constexpr std::uint8_t NO_DIGIT = 0xFF;

/// The value every character has as a digit of base64.
constexpr std::array<std::uint8_t, 256> BASE64 = [] {
  constexpr std::string_view DIGITS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::array<std::uint8_t, 256> values {};
  for(std::uint8_t &value : values)
    value = NO_DIGIT;
  for(std::size_t i = 0; i < DIGITS.size(); ++i)
    values[static_cast<unsigned char>(DIGITS[i])] = static_cast<std::uint8_t>(i);
  return values;
}();

/// The bytes that \p text stands for in base64, up to its padding. Line breaks and whatever else is no digit are passed over.
Bytes fromBase64(std::string_view text)
{
  Bytes out;
  out.reserve(text.size() / 4 * 3);
  std::uint32_t bits = 0;
  int count = 0;
  for(const char c : text) {
    if(c == '=')
      break;
    const std::uint8_t digit = BASE64[static_cast<unsigned char>(c)];
    if(digit == NO_DIGIT)
      continue;
    bits = bits << 6 | digit;
    count += 6;
    if(count >= 8) {
      count -= 8;
      out.push_back(static_cast<std::uint8_t>(bits >> count & 0xFF));
    }
  }
  return out;
}

/// The picture in \p bytes, a metadata block of FLAC: what it shows, its media type, a description, four numbers about the
/// image, and the image. Everything is counted and stored in 32-bit big-endian numbers.
std::optional<Picture> flacPicture(Bytes bytes)
{
  const auto data = std::make_shared<const Bytes>(std::move(bytes));
  const ByteView block(*data);
  std::size_t position = 4;
  const auto part = [&]() -> std::optional<ByteView> {
    const std::size_t size = block.be32(position);
    if(!block.has(position, 4) || !block.has(position + 4, size))
      return std::nullopt;
    const ByteView content = block.sub(position + 4, size);
    position += 4 + size;
    return content;
  };
  const auto type = part();
  const auto description = type ? part() : std::nullopt;
  position += 16;
  const auto image = description ? part() : std::nullopt;
  // The media type "-->" says that the address of an image is there instead of one.
  if(!image || image->empty() || fromUtf8(*type) == "-->")
    return std::nullopt;
  Picture picture;
  picture.type = static_cast<PictureType>(block.be32(0) <= 20 ? block.be32(0) : 0);
  picture.mimeType = imageType(fromUtf8(*type));
  picture.description = trimmed(fromUtf8(*description));
  return PictureAccess::at(std::move(picture), data, position - image->size(), image->size());
}

}  // namespace

void readVorbisComment(ByteView comment, TagBlock &block, std::deque<Picture> &pictures)
{
  // A vendor string and then the fields, every length a 32-bit little-endian number.
  const std::size_t vendorLength = comment.le32(0);
  if(!comment.has(4, vendorLength) || !comment.has(4 + vendorLength, 4))
    return;
  const std::size_t count = comment.le32(4 + vendorLength);
  std::size_t position = 4 + vendorLength + 4;
  for(std::size_t i = 0; i < count && comment.has(position, 4); ++i) {
    const std::size_t length = comment.le32(position);
    position += 4;
    if(!comment.has(position, length))
      break;
    const ByteView field = comment.sub(position, length);
    position += length;
    const std::size_t separator = field.chars().find('=');
    if(separator == std::string_view::npos || separator == 0)
      continue;
    const std::string name = fromUtf8(field.sub(0, separator));
    const ByteView value = field.sub(separator + 1);
    if(equalsIgnoringCase(name, "METADATA_BLOCK_PICTURE")) {
      if(auto picture = flacPicture(fromBase64(value.chars())))
        pictures.push_back(std::move(*picture));
    }
    else if(!equalsIgnoringCase(name, "COVERART")) {
      // That is an image as well, in a form that was given up for the one above.
      block.add(freeFormName(name), name, fromUtf8(value));
    }
  }
}

}  // namespace tagcomp
