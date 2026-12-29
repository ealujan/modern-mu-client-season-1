#pragma once

#include "Render/Text/FontSet.h"
#include "Render/Text/TextBox.h"

#include <string_view>

// What the original's text asks of GDI (06 § Texto): measuring, like GetTextExtentPointA, and drawing, like TextOutA
// on the DIB. A text is UTF-8 and each code point is a letter; each maximal part that is not UTF-8 is one U+FFFD
// (Core::NextUtf8CodePoint). The game's own texts are still one byte per letter (Q-C67): Windows1252Measure measures
// them.
namespace Client::Render::Text
{
// GetTextExtentPointA's SIZE: the letters' summed advance and the cell height.
struct TextExtent
{
    int width = 0;
    int height = 0;

    friend bool operator==(const TextExtent&, const TextExtent&) = default;
};

// GetTextExtentPointA on the text DC (0x57634f4): also needed by the step and the packets, like the message area when
// adding a line (0x555190).
class ITextMeasure
{
public:
    virtual ~ITextMeasure() = default;

    // An empty text measures 0 wide and the cell height.
    [[nodiscard]] virtual TextExtent Measure(FontKind font, std::string_view text) const = 0;
    // How many times 1,024's letters `font`'s are (LetterGrowth in FontSet.h): a width Measure gives, divided by it, is
    // the width at 1,024's letters. 1 where the letters do not follow a screen.
    [[nodiscard]] virtual float LetterGrowth(FontKind /*font*/) const
    {
        return 1.0f;
    }
};

class IGlyphRasterizer : public ITextMeasure
{
public:
    // TextOutA at (−firstColumn, 0), with the cell at the top (TA_TOP) and no antialiasing: sets 0xff in each `ink`
    // pixel a letter covers. Does not clear the rest: the caller passes it at 0, as 0x467060 clears the DIB. The mask
    // is TextBoxWidth columns wide and may have any number of rows (ink.size() / TextBoxWidth): a rasterizer draws
    // into as many as it gets.
    virtual void DrawInk(FontKind font, std::string_view text, int firstColumn, InkMask ink) const = 0;
};
} // namespace Client::Render::Text
