#include "Render/TooltipFrame.h"

#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

namespace Client::Render
{
void DrawTooltipFrame(SpriteBatch& sprites, int left, int top, float width, float height, Color edge, Color fill)
{
    sprites.SetColor(edge);
    const auto above = static_cast<float>(static_cast<double>(top) - 1.0);
    const auto before = static_cast<float>(static_cast<double>(left) - 1.0);
    const auto tall = static_cast<float>(static_cast<double>(height) + 1.0);
    sprites.ColorQuad(before, above, static_cast<float>(static_cast<double>(width) + 1.0), 1.0f);
    sprites.ColorQuad(before, above, 1.0f, tall);
    sprites.ColorQuad(static_cast<float>(static_cast<double>(before) + static_cast<double>(width) + 1.0), above, 1.0f,
                      tall);
    sprites.ColorQuad(before, static_cast<float>(static_cast<double>(above) + static_cast<double>(height) + 1.0),
                      static_cast<float>(static_cast<double>(width) + 2.0), 1.0f);
    sprites.SetColor(fill);
    sprites.ColorQuad(static_cast<float>(left), static_cast<float>(top), width, height);
    sprites.EnableTexture();
}
} // namespace Client::Render
