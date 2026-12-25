#pragma once

#include "Core/PixelSize.h"
#include "Core/PixelPoint.h"
#include "GameApi.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/OriginalQuad.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Ui/CursorView.h"
#include "Ui/Widget.h"

// The game cursor (0x5ac2d0): the original hides the Windows one (ShowCursor(FALSE) in WinMain, 0x4ba238, and in the
// WndProc, 0x4b3327) and draws its own at the end of each scene's UI: login (0x635560), selection (0x634980) and
// game (0x6376d7). Contract: 06 § Lo demás del login.
namespace Client::Ui
{
// Interface\Cursor.tga and Interface\CursorPush.tga, uploaded by 0x61ccb0 (0x61ccf9 and 0x61cd12) with GL_LINEAR and
// GL_CLAMP.
inline constexpr Render::TextureSlot CursorSlot{2};
inline constexpr Render::TextureSlot CursorPushSlot{3};

// The mouse position the WndProc writes (0x4b358f..0x4b35c8) and the cursor reads: x at 0x7d3682c and y at
// 0x7d36828, LOWORD · 640 / W and HIWORD · 480 / H, unsigned and unclamped (Q-C47). From `input`, in framebuffer
// pixels: the pixel below (−0.5 is −1) and its low 16 bits, like the lParam's LOWORD and HIWORD. Outside the window
// the original gets no movement (it does not capture the mouse); SDL does, with a button down, and then the cursor
// follows outside (08, P-C27 g). A position that is not a number or an empty screen gives 0.
[[nodiscard]] GAME_API Point MouseInReferenceUnits(const Input::InputState& input, Core::PixelSize screen);

// The mouse on the canvas a piece is drawn on (ADR 0031), so its hit tests read what it draws. Stretch and
// Projected: the overload above. The others: (pixel − offset) / s, floored, from the same low words; left of the canvas
// it is negative.
[[nodiscard]] GAME_API Point MouseInReferenceUnits(const Input::InputState& input, const Render::ScreenLayout& layout,
                                                   Render::Canvas canvas);

// The mouse on a canvas's transform: (pixel − offset) / scale, floored, from the same low words.
[[nodiscard]] GAME_API Point MouseInReferenceUnits(const Input::InputState& input,
                                                   const Render::CanvasTransform& transform);

// The mouse pixel the world's ray goes through: the pixel itself, since the world fills the screen (ADR 0031).
[[nodiscard]] GAME_API Core::PixelPoint MousePixelOverTheWorld(const Input::InputState& input);

// The view of a cursor of `kind` at (x - 2, y - 2) of the mouse, `widthScale` as in CursorQuad.
[[nodiscard]] GAME_API CursorView CursorViewAt(CursorKind kind, Point mouse, float widthScale);

// 0x5ac7da: the 24 × 24 cursor at (x − 2, y − 2) of 640 × 480, scaled in size and position, whole and without alpha;
// with the left button down (0x7d36874, which in login and selection only WM_LBUTTONDOWN and WM_LBUTTONUP write), the
// CursorPush (0x5ac76e). The other cursors (4 to 0xa, 0x65a and 0x68d) are the game's: chosen by 0x6c8e28 to
// 0x6c8e34, 0x78abb0c, 0x78abb20, 0x7d3a10c and 0x77f3b5c, which in login and selection are −1 or 0, and
// 0x659290(0x200) at 0x5ac61c, which is false in selection and unverified in login (08, P-C27 h).
// MuRet: `widthScale` (CursorWidthScale) narrows it so it stays square on any screen.
[[nodiscard]] GAME_API Render::OriginalQuad CursorQuad(Point mouse, bool leftDown, float widthScale = 1.0f);

// MuRet (Emanuel, 2026-12-11): what a cursor's width and the x of its place around the mouse are multiplied by so it
// stays square on `screen`, (H / 480) / (W / 640): exactly 1 on a 4:3 screen (the original's quads) and on an empty
// one, 0.75 at 1920 × 1080, where 640 × 480 units would draw it a third wider than tall.
[[nodiscard]] GAME_API float CursorWidthScale(Core::PixelSize screen);

// 0x620a00(1), glColor3f(1, 1, 1) and CursorQuad's quad with `input`'s mouse and button, square on the batch's
// screen.
GAME_API void DrawGameCursor(Render::SpriteBatch& sprites, const Input::InputState& input, Core::PixelSize screen);
} // namespace Client::Ui
