#include "Ui/HudPrimitives.h"

#include "Math/X87.h"
#include "Render/DigitQuads.h"
#include "Render/HelpBox.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"

#include <string_view>

namespace Client::Ui
{
namespace
{
using Math::F32;

// The small gauges' fill, glColor3f: the bytes of 0x5a6af0 (0x3e48c8c9 and 0x3f48c8c9).
constexpr float Of255_50 = 50.0f / 255.0f;
constexpr float Of255_200 = 200.0f / 255.0f;
// The screen edge for the clamped gauge: 640 and 433 (0x6b8cb0, 0x6b8a04), with the frame's 4 and 5.
constexpr float GaugeRight = static_cast<float>(Render::ReferenceWidth);
constexpr float GaugeBottom = 433.0f;
constexpr float FrameGrowth = 4.0f;
constexpr float FrameBack = 5.0f;
} // namespace

float DrawNumber(Render::SpriteBatch& sprites, float x, float y, int number, float width, float height)
{
    return Render::DrawDigits(sprites, DigitsSlot, x, y, number, width, height);
}

GaugeCorner KeptOnScreen(float x, float y, float width, float height)
{
    if (x < 0.0f)
        x = 0.0f;
    if (y < 0.0f)
        y = 0.0f;
    if (static_cast<double>(x) + static_cast<double>(width) + FrameGrowth > GaugeRight)
        x = F32(GaugeRight - (static_cast<double>(width) + FrameBack));
    if (static_cast<double>(y) + static_cast<double>(height) + FrameGrowth > GaugeBottom)
        y = F32(GaugeBottom - (static_cast<double>(height) + FrameBack));
    return GaugeCorner{.x = x, .y = y};
}

Render::Color GaugeFillColor(bool red)
{
    return red ? Render::Color{Of255_200, Of255_50, 0.0f, 1.0f} : Render::Color{0.0f, Of255_200, Of255_50, 1.0f};
}

void DrawHelp(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, int x, int y, std::string_view help)
{
    // 0x554346..0x55437a: SelectObject with the normal font and GetTextExtentPoint32 of the text.
    const Render::Text::TextExtent extent = text.Measure(Render::Text::FontKind::Normal, help);
    const double textWidth = static_cast<double>(extent.width) / static_cast<double>(Render::RatioX(sprites.Screen()));
    const double textHeight =
        static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(sprites.Screen()));
    const Render::BlendMode before = sprites.Blend();
    Render::DrawHelpBox(sprites, x, y, textWidth, textHeight);
    sprites.SetColor(Render::Color{});
    sprites.EnableTexture();
    // 0x55450f..0x554523: background 0 and white text, and 0x465950(x, y, text, 0, 0, 1, 0, 0x280).
    text.Draw(x, y, help,
              Render::Text::TextStyle{.font = Render::Text::FontKind::Normal,
                                      .colors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}}});
    // 0x55452d..0x554576: the previous blend, by its number (0x620980 with 0, 0x620a00(1) with 2 and 0x620a90 with 3).
    sprites.SetBlend(before);
}
} // namespace Client::Ui
