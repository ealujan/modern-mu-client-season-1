#include "Render/HelpBox.h"

#include "Math/X87.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

namespace Client::Render
{
namespace
{
using Math::F32;

constexpr Color Frame{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f};
constexpr Color Background{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 0.8f};
} // namespace

void DrawHelpBox(SpriteBatch& sprites, int x, int y, double textWidth, double textHeight)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(Frame);
    // 0x5543a3..0x5543c7: fy − 3 and fx − 2 (0x6b86b8 and 0x6b8818), stored as float.
    const auto fx = static_cast<float>(x);
    const auto fy = static_cast<float>(y);
    const float top = F32(static_cast<double>(fy) - 3.0);
    const float left = F32(static_cast<double>(fx) - 2.0);
    const float frameWidth = F32(textWidth + 4.0);
    const float frameHeight = F32(textHeight + 4.0);
    sprites.ColorQuad(left, top, frameWidth, 1.0f);
    sprites.ColorQuad(left, top, 1.0f, frameHeight);
    sprites.ColorQuad(F32(textWidth + static_cast<double>(left) + 3.0), top, 1.0f, frameHeight);
    sprites.ColorQuad(left, F32(textHeight + static_cast<double>(top) + 3.0), frameWidth, 1.0f);

    sprites.SetColor(Background);
    sprites.ColorQuad(F32(static_cast<double>(fx) - 1.0), F32(static_cast<double>(fy) - 2.0), F32(textWidth + 2.0),
                      F32(textHeight + 2.0));
}
} // namespace Client::Render
