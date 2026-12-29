#pragma once

#include "Core/Expected.h"
#include "Core/Utf8.h"
#include "Core/Windows1252BestFit.h"
#include "Data/Textures/Texture.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "support/LetterCount.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// Letters a test can read back from a text's texture (bar Task 7): the fake rasterizer's measures (6 columns a letter,
// 13 rows), and in each letter's first column a mark in row 0 and the bits of its Windows-1252 byte, the lowest first,
// in rows 1 to 8.
// The GUI draws its texts (a help's, say) into its own textures, which a test reads with DecodedText.
namespace Client::Tests
{
class CodedLetters final : public Render::Text::IGlyphRasterizer
{
public:
    static constexpr int LetterWidth = 6;
    static constexpr int Height = 13;
    static constexpr int BitCount = 8;

    // Letters `letterWidth` columns wide (a state that needs a text wider than its box, as the login's scrolled
    // account).
    explicit CodedLetters(int letterWidth = LetterWidth) : m_letterWidth(letterWidth) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind /*font*/,
                                                   std::string_view text) const override
    {
        return {LetterCount(text) * m_letterWidth, Height};
    }

    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int firstColumn,
                 Render::Text::InkMask ink) const override
    {
        const int rows = static_cast<int>(ink.size()) / Render::Text::TextBoxWidth;
        int column = -firstColumn - m_letterWidth;
        for (std::size_t offset = 0; offset < text.size();)
        {
            column += m_letterWidth;
            const std::uint8_t byte = ByteOf(text, offset);
            if (column < 0 || column >= Render::Text::TextBoxWidth)
                continue;
            for (int row = 0; row <= BitCount && row < rows; ++row)
            {
                if (row == 0 || ((byte >> (row - 1)) & 1u) != 0)
                    ink[static_cast<std::size_t>(row * Render::Text::TextBoxWidth + column)] = 0xff;
            }
        }
    }

private:
    // The Windows-1252 byte of the letter at `offset`, and `offset` after it. A byte that is not UTF-8 is the game's
    // own, from a ported drawing: the same letter in both drawings is the same mark.
    [[nodiscard]] static std::uint8_t ByteOf(std::string_view text, std::size_t& offset)
    {
        const std::size_t start = offset;
        if (const std::optional<char32_t> codePoint = Core::ReadUtf8CodePoint(text, offset))
        {
            constexpr char32_t LastCodeUnit = 0xffff;
            return *codePoint <= LastCodeUnit ? Core::Windows1252XpCodeUnit(static_cast<char16_t>(*codePoint)) : '?';
        }
        static_cast<void>(Core::NextUtf8CodePoint(text, offset));
        return static_cast<std::uint8_t>(text[start]);
    }

    int m_letterWidth;
};

// The GUI host's fonts (GuiServices::fonts) in CodedLetters, at any screen.
[[nodiscard]] inline Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
CodedLettersFor(const Render::ScreenLayout& /*layout*/)
{
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<CodedLetters>());
}

// The bytes CodedLetters drew into a text box's RGBA texture: the letters with their mark, from the first mark of
// row 0 up to the first letter without one. The box's last row, which no letter reaches, tells each column's
// background: a pixel is ink when it is not of it, so on an opaque background another color or a hole of alpha 0 (a
// chat name's blink writes its letters transparent), and on none an alpha from 128. An alpha between is a faint text's,
// no ink.
[[nodiscard]] inline std::string DecodedText(const Data::Textures::Texture& texture,
                                             int letterWidth = CodedLetters::LetterWidth)
{
    constexpr std::size_t BytesPerPixel = 4;
    constexpr std::size_t ColorBytes = 3;
    const auto pixelAt = [&texture](int row, int column)
    {
        return (static_cast<std::size_t>(row) * static_cast<std::size_t>(texture.textureWidth) +
                static_cast<std::size_t>(column)) *
               BytesPerPixel;
    };
    const auto opaque = [&texture](std::size_t pixel)
    { return pixel + 3 < texture.pixels.size() && texture.pixels[pixel + 3] >= 0x80; };
    const auto inked = [&](int row, int column)
    {
        const std::size_t pixel = pixelAt(row, column);
        const std::size_t floor = pixelAt(CodedLetters::Height - 1, column);
        if (!opaque(floor))
            return opaque(pixel);
        if (!opaque(pixel))
            return texture.pixels[pixel + 3] == 0;
        return !std::equal(texture.pixels.begin() + static_cast<std::ptrdiff_t>(pixel),
                           texture.pixels.begin() + static_cast<std::ptrdiff_t>(pixel + ColorBytes),
                           texture.pixels.begin() + static_cast<std::ptrdiff_t>(floor));
    };
    int column = 0;
    while (column < texture.width && !inked(0, column))
        ++column;
    std::string text;
    for (; column < texture.width && inked(0, column); column += letterWidth)
    {
        unsigned byte = 0;
        for (int bit = 0; bit < CodedLetters::BitCount; ++bit)
        {
            if (inked(bit + 1, column))
                byte |= 1u << bit;
        }
        text.push_back(static_cast<char>(byte));
    }
    return text;
}
} // namespace Client::Tests
