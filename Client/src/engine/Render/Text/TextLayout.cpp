#include "Render/Text/TextLayout.h"

#include "Core/PixelSize.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Client::Render::Text
{
namespace
{
// What 0x467060 measures instead of an empty text (0x6c7ae4, length 1).
constexpr std::string_view EmptyTextMeasure = "0";

// 0x554000's 0.01 (0x6b88d4), added to the width and the height before converting them to UV.
constexpr float TexelMargin = 0.01f;
static_assert(std::bit_cast<std::uint32_t>(TexelMargin) == 0x3c23d70a, "el de 0x6b88d4");

// 0x6350b0's math: the size in reference units goes back to int with the subtraction (sub at 0x6353de). Without a
// screen (a size of 0, which the original would divide by) the size is 0 and nothing moves.
int Shrink(int position, std::uint32_t sizeInReference)
{
    return static_cast<int>(static_cast<std::uint32_t>(position) - sizeInReference);
}

// _ftol (0x69fd3c): truncates toward 0.
int Truncate(double value)
{
    return static_cast<int>(value);
}

// fld of the size as float, fadd of 0.01 and fdiv by the box side on the 53-bit x87, and fstp to float. The sum fits
// exactly in a double.
float BoxUv(int size, int boxSize)
{
    return static_cast<float>((static_cast<double>(static_cast<float>(size)) + static_cast<double>(TexelMargin)) /
                              static_cast<double>(boxSize));
}
} // namespace

int RightAlignedAt(int x, TextExtent extent, Core::PixelSize screen)
{
    return Shrink(x, ReferenceFromPixelsX(static_cast<std::uint32_t>(extent.width), screen));
}

int EndingAt(int x, TextExtent extent, Core::PixelSize screen)
{
    if (screen.width <= 0)
    {
        return x;
    }
    return Truncate(static_cast<double>(x) - static_cast<double>(extent.width) / static_cast<double>(RatioX(screen)));
}

int CenteredAt(int x, TextExtent extent, Core::PixelSize screen)
{
    return Shrink(x, ReferenceFromPixelsX(static_cast<std::uint32_t>(extent.width), screen) >> 1U);
}

int BottomAlignedAt(int y, TextExtent extent, Core::PixelSize screen)
{
    return Shrink(y, ReferenceFromPixelsY(static_cast<std::uint32_t>(extent.height), screen));
}

int DesignX(int pixelX, Core::PixelSize screen)
{
    // Without a screen, like Shrink: the ratio would be 0. With the x87 at 53 bits, the division in double gives the
    // same.
    if (screen.width <= 0)
    {
        return pixelX;
    }
    return Truncate(static_cast<double>(pixelX) / static_cast<double>(RatioX(screen)));
}

int DesignY(int pixelY, Core::PixelSize screen)
{
    if (screen.height <= 0)
    {
        return pixelY;
    }
    return Truncate(static_cast<double>(pixelY) / static_cast<double>(RatioY(screen)));
}

namespace
{
std::vector<TextPiece> TextPiecesAtPixelOrigin(double textLeft, double xInPixels, int yInPixels, TextExtent extent,
                                               Core::PixelSize screen, int firstColumn = 0)
{
    const int rows = std::min(extent.height, TextBoxHeight);
    int width = extent.width - firstColumn;
    if (width > TextBoxWidth && static_cast<double>(width) + textLeft > static_cast<double>(screen.width))
        width = Truncate(static_cast<double>(screen.width) - textLeft);

    std::vector<TextPiece> pieces;
    int boxWidth = 0;
    for (int column = firstColumn; column < firstColumn + width; column += boxWidth)
    {
        const int columnInBox = column % TextBoxWidth;
        boxWidth = std::min(TextBoxWidth - columnInBox, firstColumn + width - column);
        int boxLeft = Truncate(xInPixels + static_cast<double>(column - firstColumn));
        if (boxLeft < 0)
            boxLeft = 0;
        if (boxLeft + boxWidth > screen.width)
            boxLeft = screen.width - boxWidth;

        TextPiece piece;
        piece.firstColumn = column;
        piece.width = boxWidth;
        piece.rows = rows;
        piece.quad.slot = TextureSlot{0};
        piece.quad.x = static_cast<float>(boxLeft);
        piece.quad.y = static_cast<float>(yInPixels);
        piece.quad.width = static_cast<float>(boxWidth);
        piece.quad.height = static_cast<float>(rows);
        piece.quad.u = static_cast<float>(columnInBox) / static_cast<float>(TextBoxWidth);
        piece.quad.du = BoxUv(boxWidth, TextBoxWidth);
        piece.quad.dv = BoxUv(rows, TextBoxHeight);
        pieces.push_back(piece);
    }
    return pieces;
}
} // namespace

std::vector<TextPiece> TextPieces(int x, int y, TextExtent extent, Core::PixelSize screen, int firstColumn)
{
    // DAT_05762ea8 and DAT_05762eac: W and H times the inverses of 640 and 480, as float (0x4b9441..0x4b9467), the same
    // as 0x620d50 scaling one point.
    const double ratioX = RatioX(screen);
    const double ratioY = RatioY(screen);
    const double textLeft = static_cast<double>(x) * ratioX;
    const double xInPixels = static_cast<double>(static_cast<float>(x)) * ratioX;
    const int yInPixels = Truncate(static_cast<double>(static_cast<float>(y)) * ratioY);
    return TextPiecesAtPixelOrigin(textLeft, xInPixels, yInPixels, extent, screen, firstColumn);
}

std::vector<TextPiece> TextPiecesAtPixels(int pixelX, int pixelY, TextExtent extent, Core::PixelSize screen)
{
    return TextPiecesAtPixelOrigin(static_cast<double>(pixelX), static_cast<double>(pixelX), pixelY, extent, screen);
}

CenteredInBox CenterInBox(int boxWidth, int textWidth)
{
    // 0x467120..0x46712f: mov, sub, cdq, sub, sar and lea. C++'s C division also truncates toward 0.
    const int textColumn = (boxWidth - textWidth) / 2;
    return CenteredInBox{.textColumn = textColumn, .width = textWidth + 2 * textColumn};
}

CenteredInBox CenterInBox(const ITextMeasure& measure, FontKind font, std::string_view text, int boxWidth)
{
    if (text.empty() && boxWidth == 0)
        return {};
    return CenterInBox(boxWidth, measure.Measure(font, text.empty() ? EmptyTextMeasure : text).width);
}

OriginalQuad BoxedQuad(int x, int y, int width, int rows, bool clampY, Core::PixelSize screen)
{
    // 0x554060..0x5540b4: in mode 0, against W in pixels.
    if (x < 0)
        x = 0;
    if (screen.width < x + width)
        x = screen.width - width;
    // 0x5540b6..0x55412a: the bottom cap leaves H · 47 / 640 (0x2f and 0x280) for the bar.
    if (clampY)
    {
        constexpr int BarRows = 0x2f;
        if (y < 0)
            y = 0;
        const int bottom = screen.height - screen.height * BarRows / ReferenceWidth;
        if (bottom < y + rows)
            y = bottom - rows;
    }
    OriginalQuad quad;
    quad.slot = TextureSlot{0};
    quad.x = static_cast<float>(x);
    quad.y = static_cast<float>(y);
    quad.width = static_cast<float>(width);
    quad.height = static_cast<float>(rows);
    quad.du = BoxUv(width, TextBoxWidth);
    quad.dv = BoxUv(rows, TextBoxHeight);
    return quad;
}
} // namespace Client::Render::Text
