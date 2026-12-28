#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Render/EditRows.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"

#include <cstdint>

namespace Client::Render
{
class SpriteBatch;
}

// What the old windows' views and steps share (CL8 milestone 7 and CL9 milestone 9; 06 § HUD y ventanas): the screen's
// ratios, the EDIT's bitmap, the draw's mouse and the batch's white after untextured quads. All in 640 × 480; their
// documents draw them.
namespace Client::Ui::OldDraw
{
// The re-placing messages can create an EDIT and change the focus within the same draw pass.
[[nodiscard]] OldWindowDrawView WithCurrentFocus(const OldWindowManager& manager, const OldWindowDrawView& view);

// _ftol (0x69fd3c): toward 0.
[[nodiscard]] GAME_API std::int32_t Truncate(double value);

// rx and ry (0x5762ea8 and 0x5762eac): W / 640 and H / 480 as float. Without a screen, 1.
[[nodiscard]] GAME_API double RatioX(Core::PixelSize screen);
[[nodiscard]] GAME_API double RatioY(Core::PixelSize screen);

[[nodiscard]] GAME_API float ToFloat(std::int32_t value);

// The EDIT's bitmap in pixels (0x4685ee..0x468687, Render::BitmapOfTheEdit): its width and height. `rx` and `ry` are
// the screen's ratios.
[[nodiscard]] GAME_API Render::EditBitmapSize EditBitmapOf(const OldEdit& edit, std::int32_t textWidth,
                                                           std::int32_t lineCount, double rx, double ry);

// 0x459ec0: glColor4f(1, 1, 1, 1) and glEnable(GL_TEXTURE_2D), after the untextured quads.
GAME_API void WhiteWithTexture(Render::SpriteBatch& sprites);

// 0x459f00(x, y, w, h, 1) with the draw's mouse.
[[nodiscard]] bool MouseIn(const OldWindowDrawView& view, std::int32_t x, std::int32_t y, std::int32_t width,
                           std::int32_t height);
} // namespace Client::Ui::OldDraw
