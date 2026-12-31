#pragma once

#include "Gui/GuiBox.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <optional>

namespace Client::GameGui
{
// A zone's sides as whole units, each truncated as the original's integers are.
[[nodiscard]] inline Ui::Rect RectOf(const Gui::GuiBox& box)
{
    const int left = Math::Truncate(box.left);
    const int top = Math::Truncate(box.top);
    return Ui::Rect{
        .x = left, .y = top, .width = Math::Truncate(box.right) - left, .height = Math::Truncate(box.bottom) - top};
}

[[nodiscard]] inline std::optional<Ui::Rect> RectOf(const std::optional<Gui::GuiBox>& box)
{
    return box ? std::optional(RectOf(*box)) : std::nullopt;
}

// The same from the corner: the place a window's step reads back from its document (a window whose corner the game
// keeps).
[[nodiscard]] inline Kernel::LayoutBox LayoutBoxOf(const Gui::GuiBox& box, std::int32_t cornerX = 0,
                                                   std::int32_t cornerY = 0)
{
    const Ui::Rect whole = RectOf(box);
    return Kernel::LayoutBox{
        .left = whole.x - cornerX, .top = whole.y - cornerY, .width = whole.width, .height = whole.height};
}
} // namespace Client::GameGui
