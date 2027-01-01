#include "Ui/ContextMouse.h"

#include "Kernel/WindowLayouts.h"
#include "Ui/GameUiContext.h"

#include <cstdint>

namespace Client::Ui
{
bool MouseIn(const GameUiContext& context, std::int32_t left, std::int32_t top, std::int32_t right, std::int32_t bottom)
{
    return context.mouseX >= left && context.mouseX < right && context.mouseY >= top && context.mouseY < bottom;
}

bool MouseIn(const GameUiContext& context, std::int32_t x, std::int32_t y, const Kernel::LayoutBox& box)
{
    const std::int32_t left = x + box.left;
    const std::int32_t top = y + box.top;
    return MouseIn(context, left, top, left + box.width, top + box.height);
}
} // namespace Client::Ui
