#include "Ui/HudPrimitives.h"

#include "Math/X87.h"
#include "Render/DigitQuads.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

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

} // namespace Client::Ui
