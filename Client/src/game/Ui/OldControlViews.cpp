#include "Ui/OldControlViews.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Math/FloatConstants.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Ui
{
namespace
{
// 0x461890: the arrows are 13 square at 12 from the right edge (the mouse takes them from there); the top one a point
// above the top edge and the bottom one at 12 from the bottom.
constexpr std::int32_t ArrowInset = 12;
constexpr std::int32_t ArrowSize = 13;
constexpr double Half = Math::HalfAsDouble;
} // namespace

OldListFrame FrameOfTheList(OldList& list, std::size_t size, const OldWindowDrawView& view)
{
    // The write the draw did first: 0x47b9c0 places the bar, the thumb and its height.
    PlaceTheListBar(list, size);
    const OldWindowBase& base = list.base;
    const std::int32_t mouseX = base.x + base.width - ArrowInset;
    OldListFrame frame;
    frame.left = base.x;
    frame.top = base.y - base.height;
    frame.width = base.width;
    frame.height = base.height;
    frame.trackTop = list.barTop;
    frame.trackBottom = list.barBottom;
    frame.thumbWidth = list.thumbWidth;
    frame.upPressed = view.leftClick && OldDraw::MouseIn(view, mouseX, base.y - base.height - 1, ArrowSize, ArrowSize);
    frame.downPressed = view.leftClick && OldDraw::MouseIn(view, mouseX, base.y - ArrowInset, ArrowSize, ArrowSize);
    // 0x461a53: with fewer than the rows, the thumb is the whole track.
    const bool full = ListCount(list, size) < list.rows;
    frame.thumbTop = full ? list.barTop : list.thumbY;
    frame.thumbHeight = full
                            ? static_cast<float>(static_cast<double>(list.barBottom) - static_cast<double>(list.barTop))
                            : list.thumbHeight;
    frame.placedThumbHeight = list.thumbHeight;
    frame.firstShown = static_cast<std::int32_t>(FirstShownInTheList(list));
    return frame;
}

std::string RowKindOf(const OldList& list, std::int32_t row, std::int32_t focusedList)
{
    if (list.selection != list.scroll + row + 1)
        return {};
    return focusedList == list.base.id ? "elegida-con-teclas" : "elegida";
}

OldButtonView ViewOfTheButton(const OldButton& button, const OldWindowDrawContext& context,
                              const OldWindowDrawView& view)
{
    const OldWindowBase& base = button.base;
    const bool disabled = base.state == DisabledWindow;
    const bool pressed = !disabled && button.pressed == 1;
    OldButtonView shown;
    shown.shown = base.state != HiddenWindow;
    shown.left = base.x;
    shown.top = base.y;
    shown.width = base.width;
    shown.height = base.height;
    shown.mouseOver = OldDraw::MouseIn(view, base.x, base.y, base.width, base.height);
    if (disabled)
        shown.kind = "deshabilitado";
    else if (pressed)
        shown.kind = "apretado";
    else if (shown.mouseOver)
        shown.kind = "encima";
    else
        shown.kind = "normal";
    if (!button.label)
        return shown;
    shown.label = Core::DecodeWindows1252(*button.label);
    // The label's top and left: the side less the text (in 640 x 480), plus a half, halved, from the button's corner
    // one down (two with the click) and one right with it.
    const Render::Text::TextExtent extent = context.text.Measure(context.dcFont, *button.label);
    const Core::PixelSize screen = context.sprites.Screen();
    const std::int32_t top = base.y + (pressed ? 2 : 1);
    const std::int32_t left = base.x + (pressed ? 1 : 0);
    shown.labelTop = OldDraw::Truncate(
        (static_cast<double>(base.height) - static_cast<double>(extent.height) / OldDraw::RatioY(screen) + Half) *
            Half +
        static_cast<double>(top));
    shown.labelLeft = OldDraw::Truncate(
        (static_cast<double>(base.width) - static_cast<double>(extent.width) / OldDraw::RatioX(screen) + Half) * Half +
        static_cast<double>(left));
    return shown;
}
} // namespace Client::Ui
