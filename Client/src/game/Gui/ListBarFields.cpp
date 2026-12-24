#include "Gui/ListBarFields.h"

#include "Math/X87.h"
#include "Ui/OldControlViews.h"

#include <cstdint>

namespace Client::GameGui
{
ListBarFields ListBarFieldsOf(const Ui::OldListFrame& frame)
{
    using Math::F32;
    // 0x461890: the arrows stand 12 units in from the list's edges.
    constexpr double ArrowInset = 12.0;
    const double right = static_cast<double>(static_cast<float>(frame.left)) + static_cast<double>(frame.width);
    const std::int32_t bottom = frame.top + frame.height;
    ListBarFields bar;
    bar.boxLeft = frame.left - 1;
    bar.boxTop = frame.top - 1;
    bar.boxWidth = frame.width + 1;
    bar.boxHeight = frame.height + 2;
    bar.arrowX = F32(right - ArrowInset);
    bar.upY = F32(static_cast<double>(frame.top) - 1.0);
    bar.downY = F32(static_cast<double>(bottom) - ArrowInset);
    bar.upPressed = frame.upPressed;
    bar.downPressed = frame.downPressed;
    bar.trackX1 = F32(right - static_cast<double>(frame.thumbWidth) + 1.0);
    bar.trackX2 = F32(right);
    bar.trackTop = frame.trackTop;
    bar.track = F32(static_cast<double>(frame.trackBottom) - static_cast<double>(frame.trackTop));
    bar.thumbX = F32(right - static_cast<double>(frame.thumbWidth) + 2.0);
    bar.thumbWidth = F32(static_cast<double>(frame.thumbWidth) - 2.0);
    bar.thumbTop = frame.thumbTop;
    bar.thumbHeight = frame.thumbHeight;
    bar.tipY = F32(static_cast<double>(frame.placedThumbHeight) + static_cast<double>(frame.thumbTop) - 1.0);
    return bar;
}
} // namespace Client::GameGui
