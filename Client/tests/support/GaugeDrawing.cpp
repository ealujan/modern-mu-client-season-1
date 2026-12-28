#include "support/GaugeDrawing.h"

#include "Math/X87.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/HudPrimitives.h"

namespace Client::Tests
{
namespace
{
using Math::F32;

// The small gauges' glColor3f: the bytes of 0x5a6af0 (0x3e4ccccd, 0x3e48c8c9, 0x3d20a0a1 and 0x3f48c8c9).
constexpr float Tenth2 = 0.2f;
constexpr float Of255_10 = 10.0f / 255.0f;
constexpr float Of255_50 = 50.0f / 255.0f;
constexpr float FrameGrowth = 4.0f;
} // namespace

void DrawGauge(Render::SpriteBatch& sprites, float x, float y, float width, float height, float fill, bool red,
               bool keepOnScreen)
{
    if (keepOnScreen)
    {
        const Ui::GaugeCorner kept = Ui::KeptOnScreen(x, y, width, height);
        x = kept.x;
        y = kept.y;
    }
    const float frameWidth = F32(static_cast<double>(width) + FrameGrowth);
    const float frameHeight = F32(static_cast<double>(height) + FrameGrowth);

    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{0.0f, 0.0f, 0.0f, 0.5f});
    sprites.ColorQuad(F32(static_cast<double>(x) + 1.0), F32(static_cast<double>(y) + 1.0), frameWidth, frameHeight);

    sprites.SetBlend(Render::BlendMode::Additive);
    sprites.SetColor(red ? Render::Color{Tenth2, 0.0f, 0.0f, 1.0f} : Render::Color{0.0f, Tenth2, Tenth2, 1.0f});
    sprites.ColorQuad(x, y, frameWidth, frameHeight);

    const float innerX = F32(static_cast<double>(x) + 2.0);
    const float innerY = F32(static_cast<double>(y) + 2.0);
    sprites.SetColor(red ? Render::Color{Of255_50, Of255_10, 0.0f, 1.0f}
                         : Render::Color{0.0f, Of255_50, Of255_50, 1.0f});
    sprites.ColorQuad(innerX, innerY, width, height);

    sprites.SetColor(Ui::GaugeFillColor(red));
    sprites.ColorQuad(innerX, innerY, fill, height);

    sprites.SetBlend(Render::BlendMode::Opaque);
}
} // namespace Client::Tests
