#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Ui/TooltipView.h"

#include <cstdint>
#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The box every tooltip and help is drawn with (0x5af090), from the lines of HudState::tooltip (TooltipLines.h).
namespace Client::Tooltips
{
struct TooltipBox
{
    Ui::TooltipSource source{};
    std::int32_t x = 0, y = 0, count = 0;
    std::int32_t width = 0; // 0x5af090's fourth argument: 0 to measure
    std::int32_t mode = 2;  // 0x467060's: 1 left, 2 centred, 3 right
    bool framed = true;
    Ui::TooltipAnchor anchor{};
};

// 0x5af090(x, y, lines, width, mode, frame) without its drawing, which is the documents': the box of the first `count`
// lines of HudState::tooltip, up to the first empty one. It measures each one with its font (bold with bold non-zero)
// and places, in 640 × 480:
//   - the width, the largest cx / rx (or 2 · width / rx with a width above 0) + 4, centered on x, without passing the
//     left or the right edge (W / rx − width − 1);
//   - the height, (cy · wholes + cy · 0.5 · halves) / (ry · 0.90909088), where a line that starts with '\n' is a half
//     and cy is the last measured one's;
//   - each line's kind, after its color (0x6c8e5c and 0x6c8e64 hold its text and background), and its 0x467060 mode in
//     a box of (width − 2) · rx pixels from x + 1: 1 puts the text against the left edge (the cards' portrait help,
//     0x497f3f), 2 centers it (Render::Text::CenterInBox) and 3 puts it against the right edge; one with '\n' or " "
//     only moves down half a line or one, and is no line of the view.
// Each line moves down (cy / ry) · 1.1. It leaves the DC's font and text colours as 0x5af090 does. Modes other than 1,
// 2 or 3 cut.
[[nodiscard]] GAME_API Core::Expected<Ui::TooltipView, std::string> FillTheTooltip(Ui::GameHudContext& context,
                                                                                   const TooltipBox& box);

// The view through the port, which draws it (without one nothing is drawn). Leaves white and Opaque, as 0x5af090 does.
GAME_API void ShowTheTooltip(Ui::GameHudContext& context, const Ui::TooltipView& view);

// Both: what a caller of 0x5af090 becomes.
[[nodiscard]] GAME_API Core::Expected<void, std::string> PutTheTooltip(Ui::GameHudContext& context,
                                                                       const TooltipBox& box);
} // namespace Client::Tooltips
