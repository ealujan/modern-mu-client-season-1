#include "Ui/OldControlViews.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Math/FloatConstants.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/KitColors.h"
#include "Ui/OldWindowDrawParts.h"
#include "Math/X87.h"
#include "Render/Text/TextStyle.h"
#include <algorithm>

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
// 0x468970: the multiline EDIT's bar, 13 wide (+0xd4), with the track from y + 9 to y + h - 9 and the arrows at x + w -
// 15, at y - 4 and at y + h - 9.
constexpr float EditBarWidth = 13.0f;
constexpr std::int32_t EditBarEnd = 9;
constexpr double EditArrowInset = 15.0;
constexpr std::int32_t EditArrowRise = 4;
constexpr std::int32_t EditArrowDrop = 9;
using Math::F32;
// 0x461cd0: the chosen one's band, 13 high and 3 above the row.
constexpr std::int32_t ChosenBandRise = 3;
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

OldRowBand FillTheRowBand(const OldWindowDrawContext& context, const OldList& list, std::size_t size, std::int32_t row,
                          std::int32_t focusedList)
{
    context.textColors.text = Ui::KitColors::Pearl;
    OldRowBand band;
    band.kind = RowKindOf(list, row, focusedList);
    if (!band.kind.empty())
    {
        band.left = OldDraw::ToFloat(list.base.x);
        band.top = OldDraw::ToFloat(ListRowY(list, size, row) - ChosenBandRise);
        band.width = F32(static_cast<double>(list.base.width) - static_cast<double>(list.thumbWidth) + 1.0);
        context.textColors.text = Ui::KitColors::Black;
    }
    context.textColors.background = Render::PackedColor{};
    return band;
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

OldButtonView FillTheButton(const OldButton& button, const OldWindowDrawContext& context, const OldWindowDrawView& view)
{
    OldButtonView shown = ViewOfTheButton(button, context, view);
    if (button.label)
        context.textColors = Render::Text::TextColors{.text = Ui::KitColors::Pearl};
    return shown;
}

EditBarView FillTheEditBar(OldEdit& edit, std::int32_t lineCount, const OldWindowDrawView& view)
{
    const OldWindowBase& base = edit.base;
    // GetScrollPos(SB_VERT) and EM_GETLINECOUNT, on the x87; +0xd0 / rows, to a float.
    const double position = static_cast<double>(edit.firstLine);
    const double lines = static_cast<double>(lineCount);
    const auto shown = static_cast<float>(static_cast<double>(edit.visibleLines) / lines);
    edit.barWidth = EditBarWidth;
    edit.barTop = OldDraw::ToFloat(base.y + EditBarEnd);
    edit.barBottom = OldDraw::ToFloat(base.y + base.height - EditBarEnd);
    const double track = static_cast<double>(edit.barBottom) - static_cast<double>(edit.barTop);
    edit.thumbHeight = F32(track * std::min(static_cast<double>(shown), 1.0));
    edit.thumbY = F32(static_cast<double>(edit.barTop) + track * std::min(position / lines, 1.0));
    // FILD w, FIADD x: the arrows at x + w - 15, y - 4 and y + h - 9.
    const double right = static_cast<double>(base.width) + static_cast<double>(base.x);
    EditBarView bar;
    bar.arrowX = F32(right - EditArrowInset);
    const std::int32_t mouseArrowX = base.x + base.width - static_cast<std::int32_t>(EditArrowInset);
    bar.upPressed = view.leftClick && OldDraw::MouseIn(view, mouseArrowX, base.y - EditArrowRise, ArrowSize, ArrowSize);
    bar.downPressed = view.leftClick &&
                      OldDraw::MouseIn(view, mouseArrowX, base.y + base.height - EditArrowDrop, ArrowSize, ArrowSize);
    bar.upTop = F32(static_cast<double>(base.y) - static_cast<double>(EditArrowRise));
    bar.downTop =
        F32(static_cast<double>(base.height) + static_cast<double>(base.y) - static_cast<double>(EditArrowDrop));
    bar.trackTop = edit.barTop;
    bar.trackHeight = F32(track);
    const double inner = right - static_cast<double>(edit.barWidth);
    bar.innerEdgeX = F32(inner - 2.0);
    bar.outerEdgeX = F32(right - 3.0);
    bar.thumbX = F32(inner - 1.0);
    bar.thumbWidth = F32(static_cast<double>(edit.barWidth) - 2.0);
    bar.thumbTop = edit.thumbY;
    bar.thumbHeight = edit.thumbHeight;
    bar.thumbTipTop = F32(static_cast<double>(edit.thumbY) + static_cast<double>(edit.thumbHeight) - 1.0);
    return bar;
}
} // namespace Client::Ui
