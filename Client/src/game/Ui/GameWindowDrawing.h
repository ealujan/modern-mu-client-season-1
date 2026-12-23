#pragma once

#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Ui/Widget.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// The primitives shared by the step's framed windows (CL8 milestone 6, 08 P-C92): the party (0x5f0be0) and the
// commands (0x40a650). In 640 × 480, with the GL state they leave and the text globals (0x6c8e5c, 0x6c8e64, the DC's
// font and 0x77f31b8/0x77f31bc) in HudState.
namespace Client::Kernel
{
struct ItemState;
} // namespace Client::Kernel

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Ui::WindowDrawing
{
// 0x621b60(slot, x, y, w, h, 0, 0, du, dv, 1, 1, 0): scaled in size and position, no alpha, with whatever color and
// blend are set.
void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float du,
          float dv);

// 0x471520(x, y, w, h, fill): the frame's four 2-wide lines: top and bottom with 0x117 (u 0.0390625, v 0.3125, du
// 0.6640625, dv 0.125; the bottom one 1 wider), the sides with 0x104 (u 0.00390625, v 0.3125, du 0.0078125, dv
// 0.48828125). With the fill (1), first, the untextured glColor4ub(0x92, 0x90, 0x8d, 0xc8) box (0x621aa0) and
// 0x459ec0 (the white and the texture); only the positions window asks for it (0x64f1c0).
void DrawTheFrame(Render::SpriteBatch& sprites, float x, float y, float width, float height, bool filled);

// 0x5ee220(x, y, 0), and the copy 0x5f0be0 has: Interface\Item_Back01.jpg (0x104), 190 × 256 at (x, y), and
// Item_Back02.jpg (0x105), 190 × 177 at y + 256 (0x6b8840, the x87 sum stored as float), both with du = 0.7421875 and
// dv = 1 and 0.69140625.
void DrawTheWindowBack(Render::SpriteBatch& sprites, std::int32_t x, std::int32_t y);

// SelectObject on the text DC (0x57634f4): the font the following texts measure and draw with.
void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font);

// 0x554180(x, y, text, 0, 0, 0): mode 1 from x, with the DC's font and the colors of 0x6c8e5c and 0x6c8e64. An empty
// text is not drawn but is measured all the same: its size in 640 × 480 stays in 0x77f31b8 and 0x77f31bc.
void DrawText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text);

// What 0x554180 and 0x5542f0 leave in 0x77f31b8 and 0x77f31bc after drawing `text` (limit 0: no box): the measure
// in the DC's font, the width clipped to `limit` if positive and smaller, scaled to 640 × 480. The fills keep it
// without drawing.
void KeepTheMeasure(Ui::GameHudContext& context, std::string_view text, std::int32_t limit);

// KeepTheMeasure with DrawTitle's box.
void KeepTheTitleMeasure(Ui::GameHudContext& context, std::string_view text);

// The width of a 0x554180 box in pixels: W · k / 640, the unsigned division of 0x5f0cd6..0x5f0cef.
[[nodiscard]] std::int32_t BoxWidth(const Ui::GameHudContext& context, std::uint32_t designWidth);

// 0x554180(x, y, text, box, 1, ·): 0x467060 with mode 2 centers the text in a box of `box` pixels starting at
// _ftol(x · rx), with the background over the whole box (Render::Text::CenterInBox and ITextDrawer::DrawColumns,
// Q-C710), and leaves in 0x77f31b8 the width clipped to the box. An empty text measures "0" and draws only the
// background; empty and with no box, nothing.
void DrawInBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, std::int32_t box);

// 0x5542f0(x, y, text, 0, 1, 0) and 0x5542f0(x, y, text, box, 2, 0): DrawText and DrawInBox without 0x554180's
// measure, so 0x77f31b8 and 0x77f31bc keep what they had.
void DrawTextWithoutMeasure(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text);
void DrawInBoxWithoutMeasure(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                             std::int32_t box);

// 0x554180(x, y, text, width, 0, ·): 0x467060 with mode 1 and a width, the box of that width from x
// (0x467102..0x467119); if the text is wider, it shows from column cx − width. Leaves the measure clipped to the width,
// like DrawInBox.
void DrawClipped(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                 std::int32_t width);

// 0x554180(x, y, text, 120 · W / 640, 1, 3), a window's title: DrawInBox with the 120 box.
void DrawTitle(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text);

// 0x554180(x, y, text, width · W / 640, 1, p6), the same as DrawTitle with another box (CL9 milestone 2): the quest
// name goes in a 150 one (0x41bedc and 0x41c322), and the event NPC windows (0x5f58f0, CL9 milestone 11) use 116, 120
// or 130. The sixth argument reaches 0x467060, which does not read it.
void DrawInBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
               std::uint32_t designWidth);

// 0x623690(x, y, text): x − (cx · 640 / W) / 2 and 0x554180(…, 0, 0, 0).
void DrawCenteredText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text);

// The windows' close button (0x5f11c2 in the party, 0x40a78e in the commands and 0x5f74a3 in the character):
// glColor3f(1, 1, 1) and Interface\exit_01.jpg (0x118), 24 × 24 at (x + 25, y + 395), x87 sums stored as float, with
// du = dv = 0.75. Returns whether the mouse is inside (x87: left ≤ mouse < left + 24).
[[nodiscard]] bool DrawTheCloseButton(Ui::GameHudContext& context, std::int32_t x, std::int32_t y);

// DrawTheCloseButton's quad, without the hover.
void DrawTheCloseQuad(Render::SpriteBatch& sprites, std::int32_t x, std::int32_t y);

// The close button's help box (0x554340) at the corner (x, y), with whatever the DC holds: DrawHelp's own colors.
void DrawTheCloseHelpBox(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, std::int32_t x, std::int32_t y,
                         std::string_view help);

// What DrawTheCloseHelp leaves in the DC: the normal font and the text white on a transparent background.
void LeaveTheCloseHelp(Ui::GameHudContext& context);

// What follows with the mouse over the close button: the normal font, the colors −1 and 0xff000000 and the help
// (0x554340) at (_ftol(x + 25), _ftol(y + 395) − 13), which leaves the normal font and the colors −1 and 0.
void DrawTheCloseHelp(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view help);

// 0x5e22d0(item): the item's warning color (+0x44, written by 0x5aac20). With another value, whatever is set.
void SetWarningColor(Render::SpriteBatch& sprites, const Kernel::ItemState& item);

// 0x5e3660(x, y, grid, columns, rows): a 20 × 20 box per slot, in the warning color of whatever is there (empty ones
// too): Item_box (0x115) empty, InventoryBox2 (0x116) with a type. Used by the inventory and the NPC windows.
void DrawTheGridBoxes(Render::SpriteBatch& sprites, float x, float y, std::span<const Kernel::ItemState> cells,
                      std::size_t columns, std::size_t rows);

// The mouse's FILD against the float box: left ≤ x < left + size and top ≤ y < top + size, with the sums on the x87.
[[nodiscard]] bool MouseInSquare(const Ui::GameHudContext& context, float left, float top, float size);

// The same against a box with a whole width and height (a layout's): left ≤ x < left + width and top ≤ y < top +
// height.
[[nodiscard]] bool MouseInBox(Ui::Point mouse, float left, float top, std::int32_t width, std::int32_t height);
} // namespace Client::Ui::WindowDrawing
