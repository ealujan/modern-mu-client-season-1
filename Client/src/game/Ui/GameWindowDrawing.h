#pragma once

#include "Ui/BoxedText.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <string_view>

// The primitives shared by the step's framed windows (CL8 milestone 6, 08 P-C92): the party (0x5f0be0) and the
// commands (0x40a650). In 640 × 480, with the GL state they leave and the text globals (0x6c8e5c, 0x6c8e64, the DC's
// font and 0x77f31b8/0x77f31bc) in HudState.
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

// SelectObject on the text DC (0x57634f4): the font the following texts measure and draw with.
void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font);

// 0x554180(x, y, text, 0, 0, 0): mode 1 from x, with the DC's font and the colors of 0x6c8e5c and 0x6c8e64. An empty
// text is not drawn but is measured all the same: its size in 640 × 480 stays in 0x77f31b8 and 0x77f31bc.
void DrawText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text);

// What 0x554180 and 0x5542f0 leave in 0x77f31b8 and 0x77f31bc after drawing `text` (limit 0: no box): the measure
// in the DC's font, the width clipped to `limit` if positive and smaller, scaled to 640 × 480. The fills keep it
// without drawing.
void KeepTheMeasure(Ui::GameHudContext& context, std::string_view text, std::int32_t limit);

// KeepTheMeasure with the title box's width (120 · W / 640).
void KeepTheTitleMeasure(Ui::GameHudContext& context, std::string_view text);

// The width of a 0x554180 box in pixels: W · k / 640, the unsigned division of 0x5f0cd6..0x5f0cef.
[[nodiscard]] std::int32_t BoxWidth(const Ui::GameHudContext& context, std::uint32_t designWidth);

// 0x5542f0(x, y, text, box, 2, 0) as a view (0x467060 in mode 2): the columns the text goes out in, centered in a box
// of `box` pixels, by the DC's font; nothing is drawn. Empty and without a box, the text as it is.
[[nodiscard]] Ui::BoxedText CenteredText(Ui::GameHudContext& context, std::string_view bytes, std::int32_t box);

// 0x623690(x, y, text): x − (cx · 640 / W) / 2 and 0x554180(…, 0, 0, 0).
void DrawCenteredText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text);

// What the close button's help (0x554340) leaves in the DC: the normal font and the text white on a transparent
// background.
void LeaveTheCloseHelp(Ui::GameHudContext& context);

// The mouse's FILD against the float box: left ≤ x < left + size and top ≤ y < top + size, with the sums on the x87.
[[nodiscard]] bool MouseInSquare(const Ui::GameHudContext& context, float left, float top, float size);

// The same against a box with a whole width and height (a layout's): left ≤ x < left + width and top ≤ y < top +
// height.
[[nodiscard]] bool MouseInBox(Ui::Point mouse, float left, float top, std::int32_t width, std::int32_t height);
} // namespace Client::Ui::WindowDrawing
