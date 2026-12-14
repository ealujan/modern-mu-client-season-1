#pragma once

#include "EngineApi.h"
#include "Render/SpriteBatch.h"

// 0x554340's box, the framed help that shows on hover (06 § HUD y ventanas), without its text.
namespace Client::Render
{
// With 0x620a00(1)'s blend, a one-point black frame at (x − 2, y − 3, textWidth + 4, textHeight + 4) and a black
// background with alpha 0.8 at (x − 1, y − 2, textWidth + 2, textHeight + 2), the text's size in 640 × 480 (its pixels
// over the screen's ratios). The quads leave the texture and the alpha test off and the color at the background's.
ENGINE_API void DrawHelpBox(SpriteBatch& sprites, int x, int y, double textWidth, double textHeight);
} // namespace Client::Render
