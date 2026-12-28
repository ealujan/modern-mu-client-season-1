#pragma once

#include "GameApi.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/SpriteVertex.h"

// The game HUD's shared primitives (06 § HUD y ventanas, CL8 milestone 2): the FontTest digits (0x6218f0), the small
// gauges (0x5a6af0) and the framed help that shows on hover (0x554340). All in 640 × 480 and with the GL state they
// leave, as in the original.
namespace Client::Ui
{
// Interface\FontTest.tga, the digits' atlas (Assets::DamageTextureSet): 16 columns of 16 pixels in a 32-pixel row of
// the 64 in height.
inline constexpr Render::TextureSlot DigitsSlot{1};

// 0x6218f0(x, y, n, w, h): Render::DrawDigits from the FontTest slot. Returns the final x.
GAME_API float DrawNumber(Render::SpriteBatch& sprites, float x, float y, int number, float width, float height);

// The corner of a gauge.
struct GaugeCorner
{
    float x = 0.0f;
    float y = 0.0f;
};

// Where 0x5a6af0's clamp puts a gauge of `width` x `height`: a negative x or y goes to 0, and if x + w + 4 passes 640
// the x is 640 - (w + 5) (and the same with 433 and the height).
[[nodiscard]] GAME_API GaugeCorner KeptOnScreen(float x, float y, float width, float height);

// glColor3f of a gauge's fill, the colour 0x5a6af0 leaves in the batch.
[[nodiscard]] GAME_API Render::Color GaugeFillColor(bool red);

} // namespace Client::Ui
