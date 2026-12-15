#pragma once

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

// Letters a test can read back from a text's texture (bar Task 7): the fake rasterizer's measures (6 columns a letter,
// 13 rows), and in each letter's first column a mark in row 0 and its byte's bits, the lowest first, in rows 1 to 8.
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
        return {static_cast<int>(text.size()) * m_letterWidth, Height};
    }

    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int firstColumn,
                 Render::Text::InkMask ink) const override
    {
        const int rows = static_cast<int>(ink.size()) / Render::Text::TextBoxWidth;
        for (std::size_t letter = 0; letter < text.size(); ++letter)
        {
            const int column = static_cast<int>(letter) * m_letterWidth - firstColumn;
            if (column < 0 || column >= Render::Text::TextBoxWidth)
                continue;
            const auto byte = static_cast<unsigned char>(text[letter]);
            for (int row = 0; row <= BitCount && row < rows; ++row)
            {
                if (row == 0 || ((byte >> (row - 1)) & 1u) != 0)
                    ink[static_cast<std::size_t>(row * Render::Text::TextBoxWidth + column)] = 0xff;
            }
        }
    }

private:
    int m_letterWidth;
};

// The GUI host's fonts (GuiServices::fonts) in CodedLetters, at any screen.
[[nodiscard]] inline Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
CodedLettersFor(const Render::ScreenLayout& /*layout*/)
{
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<CodedLetters>());
}

// The bytes CodedLetters drew into a text box's RGBA texture from its first column: the letters with their mark, up
// to the first without one. A pixel with alpha from 128 is ink.
[[nodiscard]] inline std::string DecodedText(const Data::Textures::Texture& texture)
{
    constexpr std::size_t RgbaBytes = 4;
    const auto inked = [&texture](int row, int column)
    {
        const std::size_t pixel = static_cast<std::size_t>(row) * static_cast<std::size_t>(texture.textureWidth) +
                                  static_cast<std::size_t>(column);
        return pixel * RgbaBytes + 3 < texture.pixels.size() && texture.pixels[pixel * RgbaBytes + 3] >= 0x80;
    };
    std::string text;
    for (int column = 0; column < texture.width && inked(0, column); column += CodedLetters::LetterWidth)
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
