#pragma once

#include "EngineApi.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace Client::Core
{
// What stands for a part of a text that is not UTF-8.
inline constexpr char32_t ReplacementCodePoint = 0xfffd;

// Advances `offset` only if the scalar is well-formed.
[[nodiscard]] ENGINE_API std::optional<char32_t> ReadUtf8CodePoint(std::string_view text, std::size_t& offset);

// The code point at `offset`, which is before the text's end, and `offset` after it. A part that is not UTF-8 is one
// ReplacementCodePoint for each maximal subpart (Unicode's, as WHATWG decodes), so a text is always read to its end.
[[nodiscard]] inline char32_t NextUtf8CodePoint(std::string_view text, std::size_t& offset);

// NextUtf8CodePoint of a byte that is not ASCII.
[[nodiscard]] ENGINE_API char32_t NextNonAsciiCodePoint(std::string_view text, std::size_t& offset);

// The bytes of the text's first `characters` code points, as NextUtf8CodePoint reads them; the whole text's if it has
// fewer.
[[nodiscard]] ENGINE_API std::size_t Utf8OffsetOf(std::string_view text, std::size_t characters);

// Inline for the game's fonts, which read every letter that a frame measures, nearly all of them ASCII.
inline char32_t NextUtf8CodePoint(std::string_view text, std::size_t& offset)
{
    constexpr unsigned char FirstNonAscii = 0x80;
    const auto first = static_cast<unsigned char>(text[offset]);
    if (first >= FirstNonAscii)
    {
        return NextNonAsciiCodePoint(text, offset);
    }
    ++offset;
    return first;
}
} // namespace Client::Core
