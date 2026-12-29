#pragma once

#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "support/LetterCount.h"

#include <cstddef>
#include <string_view>

// Each code point is a letter `letterWidth` columns wide and the cell is `height` rows, in all four fonts. Each
// letter's ink is the 3 × 4 block at its cell's top left, so a test knows which pixel has a letter. Counts calls, for
// the cache.
namespace Client::Tests
{
class FakeGlyphRasterizer final : public Render::Text::IGlyphRasterizer
{
public:
    static constexpr int InkWidth = 3;
    static constexpr int InkHeight = 4;

    explicit FakeGlyphRasterizer(int letterWidth = 6, int height = 13) : m_letterWidth(letterWidth), m_height(height) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind /*font*/,
                                                   std::string_view text) const override
    {
        ++measureCalls;
        return {LetterCount(text) * m_letterWidth, m_height};
    }

    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int firstColumn,
                 Render::Text::InkMask ink) const override
    {
        ++drawCalls;
        const int rows = static_cast<int>(ink.size()) / Render::Text::TextBoxWidth;
        const int letters = LetterCount(text);
        for (int letter = 0; letter < letters; ++letter)
        {
            const int left = letter * m_letterWidth - firstColumn;
            for (int row = 0; row < InkHeight && row < m_height && row < rows; ++row)
            {
                for (int column = left; column < left + InkWidth; ++column)
                {
                    if (column >= 0 && column < Render::Text::TextBoxWidth)
                    {
                        ink[static_cast<std::size_t>(row * Render::Text::TextBoxWidth + column)] = 0xff;
                    }
                }
            }
        }
    }

    mutable int measureCalls = 0;
    mutable int drawCalls = 0;

private:
    int m_letterWidth;
    int m_height;
};
} // namespace Client::Tests
