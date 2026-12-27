#pragma once

#include "Render/SpriteBatch.h"

// The small gauge as the game drew it before season1's documents (over the world Task 4): the life bars' views are
// drawn with it, and the tests of the gauge's place and colors.
namespace Client::Tests
{
// 0x5a6af0(x, y, w, h, fill, red, clamp): the small gauge of the helper and of the summon's life. With `keepOnScreen`
// it fits it in (0..640, 0..433): a negative x or y goes to 0, and if x + w + 4 passes 640 the x is 640 − (w + 5) (and
// the same with 433 and the height). Then the shadow (0x620a00(1), black with alpha 0.5, (x + 1, y + 1, w + 4,
// h + 4)), and with the additive blend the frame (0.2, 0, 0) or (0, 0.2, 0.2) at (x, y, w + 4, h + 4), the background
// (50, 10, 0)/255 or (0, 50, 50)/255 at (x + 2, y + 2, w, h) and the fill, (200, 50, 0)/255 or (0, 200, 50)/255, at
// (x + 2, y + 2, fill, h). Ends with 0x620980, without blend.
void DrawGauge(Render::SpriteBatch& sprites, float x, float y, float width, float height, float fill, bool red,
               bool keepOnScreen);
} // namespace Client::Tests
