#pragma once

#include "Core/Utf8.h"

#include <cstddef>
#include <string_view>

// The letters of a text as the game's rasterizer counts them (IGlyphRasterizer.h), for the test doubles that give every
// letter the same width. A ported drawing hands them the game's Windows-1252 bytes: an accented byte beside ASCII ones
// is not UTF-8, and counts as the one letter it is.
namespace Client::Tests
{
[[nodiscard]] inline int LetterCount(std::string_view text)
{
    int letters = 0;
    for (std::size_t offset = 0; offset < text.size(); ++letters)
    {
        static_cast<void>(Core::NextUtf8CodePoint(text, offset));
    }
    return letters;
}
} // namespace Client::Tests
