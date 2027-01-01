#pragma once

#include "EngineApi.h"

#include <string_view>

// Only A to Z, as Windows compares an ASCII file name (outside ASCII Windows folds more letters; this does not).
// std::tolower does not fit: it depends on the C locale and is undefined behavior with a negative char, as any byte
// >= 0x80 of UTF-8 or Windows code page text is. Those bytes compare as they are.
namespace Client::Core
{
[[nodiscard]] ENGINE_API char ToLowerAscii(char c);

// An embedded '\0' is one more byte.
[[nodiscard]] ENGINE_API bool EqualsIgnoringAsciiCase(std::string_view a, std::string_view b);
[[nodiscard]] ENGINE_API bool EndsWithIgnoringAsciiCase(std::string_view text, std::string_view suffix);

// The <cctype> classes of the "C" locale, defined for a negative char too: no byte >= 0x80 is in them.
[[nodiscard]] constexpr bool IsAsciiDigit(int letter)
{
    return letter >= '0' && letter <= '9';
}

[[nodiscard]] constexpr bool IsAsciiLetter(int letter)
{
    return (letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z');
}

[[nodiscard]] constexpr bool IsAsciiBlank(int letter)
{
    return letter == ' ' || letter == '\t';
}

[[nodiscard]] constexpr bool IsAsciiSpace(int letter)
{
    return letter == ' ' || (letter >= '\t' && letter <= '\r');
}

[[nodiscard]] constexpr bool IsAsciiControl(int letter)
{
    return (letter >= 0 && letter < ' ') || letter == 0x7f;
}
} // namespace Client::Core
