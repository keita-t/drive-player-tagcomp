// SPDX-License-Identifier: Apache-2.0
#ifndef TAGCOMP_SRC_TEXT_H
#define TAGCOMP_SRC_TEXT_H

#include <optional>
#include <string>
#include <string_view>

#include "core/bytes.h"

namespace tagcomp {

// The functions below turn the bytes of a string into UTF-8. The string ends at its first NUL, if it
// has one. What cannot be decoded becomes U+FFFD, so the result is always valid UTF-8.

std::string fromUtf8(ByteView bytes);
std::string fromLatin1(ByteView bytes);
std::string fromMacRoman(ByteView bytes);
std::string fromUtf16Le(ByteView bytes);
std::string fromUtf16Be(ByteView bytes);

/// UTF-16 after a byte-order mark; big-endian without one.
std::string fromUtf16WithMark(ByteView bytes);

/// For formats that do not tell the encoding of their strings: UTF-8 if the bytes up to the first NUL
/// are valid UTF-8, and Latin-1 otherwise. Writers use UTF-8 or a legacy code page there, and only the
/// first can be told from the bytes.
std::string fromUtf8OrLatin1(ByteView bytes);

/// The bytes before the first NUL.
ByteView untilNul(ByteView bytes);

/// Where the string that starts at \p start of \p bytes ends: at the first zero of \p unit bytes, 1 or 2, or where there is no room for
/// another one.
std::size_t endOfString(ByteView bytes, std::size_t start, std::size_t unit);

bool isUtf8(ByteView bytes);

/// \p text without the white space around it, that of Unicode included.
std::string trimmed(std::string_view text);

/// \p text with its ASCII letters in upper case.
std::string upperCase(std::string_view text);

/// Whether \p text has no other characters than digits.
bool hasOnlyDigits(std::string_view text);

/// Whether the two are the same but for the case of ASCII letters.
bool equalsIgnoringCase(std::string_view a, std::string_view b);

/// The number the digits at the start of \p text make, or nothing if there are none, if it is zero or
/// if it is too large.
std::optional<int> leadingNumber(std::string_view text);

/// The first four digits in a row, or nothing if there are none or if they are 0000.
std::optional<int> firstYear(std::string_view text);

}  // namespace tagcomp

#endif
