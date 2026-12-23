#pragma once

#include "GameApi.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteVertex.h"

#include <string_view>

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

// 0x5a6af0(x, y, w, h, fill, red, clamp): the small gauge of the helper and of the summon's life. With `keepOnScreen`
// it fits it in (0..640, 0..433): a negative x or y goes to 0, and if x + w + 4 passes 640 the x is 640 − (w + 5) (and
// the same with 433 and the height). Then the shadow (0x620a00(1), black with alpha 0.5, (x + 1, y + 1, w + 4,
// h + 4)), and with the additive blend the frame (0.2, 0, 0) or (0, 0.2, 0.2) at (x, y, w + 4, h + 4), the background
// (50, 10, 0)/255 or (0, 50, 50)/255 at (x + 2, y + 2, w, h) and the fill, (200, 50, 0)/255 or (0, 200, 50)/255, at
// (x + 2, y + 2, fill, h). Ends with 0x620980, without blend.
GAME_API void DrawGauge(Render::SpriteBatch& sprites, float x, float y, float width, float height, float fill, bool red,
                        bool keepOnScreen);

// 0x554340(x, y, text): `help` with the normal font, white on a transparent background (0x6c8e5c at −1 and 0x6c8e64
// at 0, left that way), inside Render::DrawHelpBox's frame and background for its size: cx and cy in pixels over the
// screen's rx and ry. Saves the previous blend (0x7d366dc) and restores it at the end; the color stays white.
GAME_API void DrawHelp(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, int x, int y,
                       std::string_view help);
} // namespace Client::Ui
