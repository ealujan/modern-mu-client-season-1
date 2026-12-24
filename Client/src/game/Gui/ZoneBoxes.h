#pragma once

#include "Gui/GuiBox.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"

#include <cstdint>

namespace Client::GameGui
{
// A zone's sides as whole units, truncated as the original's integers are, from the corner: the place a window's step
// reads back from its document (a window whose corner the game keeps).
[[nodiscard]] inline Kernel::LayoutBox LayoutBoxOf(const Gui::GuiBox& box, std::int32_t cornerX, std::int32_t cornerY)
{
    const std::int32_t left = Math::Truncate(box.left);
    const std::int32_t top = Math::Truncate(box.top);
    return Kernel::LayoutBox{.left = left - cornerX,
                             .top = top - cornerY,
                             .width = Math::Truncate(box.right) - left,
                             .height = Math::Truncate(box.bottom) - top};
}
} // namespace Client::GameGui
