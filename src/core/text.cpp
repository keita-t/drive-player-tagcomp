// SPDX-License-Identifier: Apache-2.0
#include "core/text.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace tagcomp {

namespace {

constexpr char32_t REPLACEMENT = 0xFFFD;

void append(std::string &out, char32_t c)
{
  if(c < 0x80) {
    out += static_cast<char>(c);
  }
  else if(c < 0x800) {
    out += static_cast<char>(0xC0 | c >> 6);
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
  else if(c < 0x10000) {
    out += static_cast<char>(0xE0 | c >> 12);
    out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
  else {
    out += static_cast<char>(0xF0 | c >> 18);
    out += static_cast<char>(0x80 | (c >> 12 & 0x3F));
    out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
}

/// One character of UTF-8, or the bytes that are not one: `length` of them, up to the first byte that
/// cannot continue the character that began.
struct Decoded {
  char32_t character = REPLACEMENT;
  std::size_t length = 1;
  bool valid = false;
};

/// Decodes the character at \p offset, which must lie inside \p bytes.
Decoded decodeUtf8(ByteView bytes, std::size_t offset)
{
  const std::uint8_t first = bytes[offset];
  if(first < 0x80)
    return {first, 1, true};

  std::size_t length = 0;
  char32_t character = 0;
  // The second byte's range is narrower after some first bytes, which rules out overlong forms, surrogates and
  // characters past U+10FFFF.
  std::uint8_t low = 0x80;
  std::uint8_t high = 0xBF;
  if(first >= 0xC2 && first <= 0xDF) {
    length = 2;
    character = first & 0x1F;
  }
  else if(first >= 0xE0 && first <= 0xEF) {
    length = 3;
    character = first & 0x0F;
    if(first == 0xE0)
      low = 0xA0;
    else if(first == 0xED)
      high = 0x9F;
  }
  else if(first >= 0xF0 && first <= 0xF4) {
    length = 4;
    character = first & 0x07;
    if(first == 0xF0)
      low = 0x90;
    else if(first == 0xF4)
      high = 0x8F;
  }
  else {
    return {};
  }
  for(std::size_t i = 1; i < length; ++i) {
    if(offset + i >= bytes.size())
      return {REPLACEMENT, i, false};
    const std::uint8_t next = bytes[offset + i];
    if(next < low || next > high)
      return {REPLACEMENT, i, false};
    character = character << 6 | (next & 0x3F);
    low = 0x80;
    high = 0xBF;
  }
  return {character, length, true};
}

/// Where the ASCII characters that start at \p offset end. Most text has nothing else, so eight of them are taken at once.
std::size_t endOfAscii(ByteView bytes, std::size_t offset)
{
  std::uint64_t eight;
  for(; bytes.has(offset, sizeof eight); offset += sizeof eight) {
    std::memcpy(&eight, bytes.data() + offset, sizeof eight);
    if(eight & 0x8080808080808080)
      break;
  }
  while(offset < bytes.size() && bytes[offset] < 0x80)
    ++offset;
  return offset;
}

std::string fromUtf16(ByteView bytes, bool bigEndian)
{
  const auto unit = [&](std::size_t offset) -> char32_t {
    return bigEndian ? bytes.be16(offset) : bytes.le16(offset);
  };
  std::string out;
  out.reserve(bytes.size());
  for(std::size_t i = 0; i + 1 < bytes.size(); i += 2) {
    char32_t c = unit(i);
    if(c == 0)
      break;
    if(c >= 0xD800 && c <= 0xDFFF) {
      const char32_t next = i + 3 < bytes.size() ? unit(i + 2) : 0;
      if(c <= 0xDBFF && next >= 0xDC00 && next <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (next - 0xDC00);
        i += 2;
      }
      else {
        c = REPLACEMENT;
      }
    }
    append(out, c);
  }
  return out;
}

bool isSpace(char32_t c)
{
  return (c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

bool isDigit(char c)
{
  return c >= '0' && c <= '9';
}

char upperCase(char c)
{
  return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

/// Mac Roman's characters for the bytes 0x80 to 0xFF, as Apple's current mapping has them (0xDB is the
/// euro sign).
constexpr std::array<char32_t, 128> MAC_ROMAN_UPPER_HALF {
  0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1, 0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
  0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3, 0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
  0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF, 0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
  0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211, 0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
  0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB, 0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
  0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA, 0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
  0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1, 0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
  0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
};

}  // namespace

ByteView untilNul(ByteView bytes)
{
  return bytes.sub(0, bytes.chars().find('\0'));
}

std::size_t endOfString(ByteView bytes, std::size_t start, std::size_t unit)
{
  if(unit == 1)
    return start + untilNul(bytes.sub(start)).size();
  std::size_t end = start;
  while(bytes.has(end, 2) && (bytes[end] != 0 || bytes[end + 1] != 0))
    end += 2;
  return end;
}

bool isUtf8(ByteView bytes)
{
  for(std::size_t i = 0; i < bytes.size();) {
    // Only where there is such a character: text in other scripts has few of them, and looking after each letter takes longer.
    if(bytes[i] < 0x80) {
      i = endOfAscii(bytes, i);
      continue;
    }
    const Decoded decoded = decodeUtf8(bytes, i);
    if(!decoded.valid)
      return false;
    i += decoded.length;
  }
  return true;
}

std::string fromUtf8(ByteView bytes)
{
  bytes = untilNul(bytes);
  if(isUtf8(bytes))
    return std::string(bytes.chars());
  std::string out;
  out.reserve(bytes.size());
  for(std::size_t i = 0; i < bytes.size();) {
    const Decoded decoded = decodeUtf8(bytes, i);
    append(out, decoded.character);
    i += decoded.length;
  }
  return out;
}

std::string fromLatin1(ByteView bytes)
{
  std::string out;
  for(const std::uint8_t byte : untilNul(bytes))
    append(out, byte);
  return out;
}

std::string fromMacRoman(ByteView bytes)
{
  std::string out;
  for(const std::uint8_t byte : untilNul(bytes))
    append(out, byte < 0x80 ? static_cast<char32_t>(byte) : MAC_ROMAN_UPPER_HALF[byte - 0x80U]);
  return out;
}

std::string fromUtf16Le(ByteView bytes)
{
  return fromUtf16(bytes, false);
}

std::string fromUtf16Be(ByteView bytes)
{
  return fromUtf16(bytes, true);
}

std::string fromUtf16WithMark(ByteView bytes)
{
  if(bytes.be16(0) == 0xFFFE)
    return fromUtf16Le(bytes.sub(2));
  return fromUtf16Be(bytes.sub(bytes.be16(0) == 0xFEFF ? 2 : 0));
}

std::string fromUtf8OrLatin1(ByteView bytes)
{
  bytes = untilNul(bytes);
  return isUtf8(bytes) ? std::string(bytes.chars()) : fromLatin1(bytes);
}

std::string trimmed(std::string_view text)
{
  const ByteView bytes(reinterpret_cast<const std::uint8_t *>(text.data()), text.size());
  std::size_t begin = 0;
  std::size_t end = bytes.size();
  while(begin < end) {
    const Decoded first = decodeUtf8(bytes, begin);
    if(!first.valid || !isSpace(first.character))
      break;
    begin += first.length;
  }
  while(begin < end) {
    // The last character starts at the last byte that does not continue one.
    std::size_t start = end - 1;
    while(start > begin && (bytes[start] & 0xC0) == 0x80)
      --start;
    const Decoded last = decodeUtf8(bytes, start);
    if(!last.valid || start + last.length != end || !isSpace(last.character))
      break;
    end = start;
  }
  return std::string(text.substr(begin, end - begin));
}

std::string upperCase(std::string_view text)
{
  std::string out(text);
  for(char &c : out)
    c = upperCase(c);
  return out;
}

bool hasOnlyDigits(std::string_view text)
{
  return std::all_of(text.begin(), text.end(), isDigit);
}

bool equalsIgnoringCase(std::string_view a, std::string_view b)
{
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return upperCase(x) == upperCase(y); });
}

std::optional<int> leadingNumber(std::string_view text)
{
  long long value = 0;
  for(const char c : text) {
    if(!isDigit(c))
      break;
    value = value * 10 + (c - '0');
    if(value > std::numeric_limits<int>::max())
      return std::nullopt;
  }
  return value > 0 ? std::optional<int>(static_cast<int>(value)) : std::nullopt;
}

std::optional<int> firstYear(std::string_view text)
{
  for(std::size_t i = 0; i + 4 <= text.size(); ++i) {
    if(const std::string_view four = text.substr(i, 4); hasOnlyDigits(four))
      return leadingNumber(four);
  }
  return std::nullopt;
}

}  // namespace tagcomp
