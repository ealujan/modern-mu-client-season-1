#include "Tooltips/TooltipBox.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"
#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TooltipFrame.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/HudState.h"
#include "Ui/GameHudContext.h"
#include "Ui/TooltipView.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tooltips
{
namespace
{
using Math::Truncate;
using Render::BlendMode;
using Render::Color;

// 0x6ba26c: the box line is 1.1 times its height.
constexpr float LineHeightInverse = 0.90909088f;
// 0x6b8830: how far each line moves down, in lines.
constexpr float LineAdvance = 1.1f;
// 0x6b8a44 and 0x6b8818: the width margin and what is subtracted from the text box.
constexpr double WidthMargin = 4.0;
constexpr double TextBoxMargin = 2.0;
// 0x5af36f: 0x467060's modes: against the left edge, centered in the box and against the right edge (0x5af9b0).
constexpr std::int32_t LeftAlignedMode = 1;
constexpr std::int32_t CenteredMode = 2;
constexpr std::int32_t RightAlignedMode = 3;

Render::Text::FontKind FontOf(std::int32_t bold)
{
    return bold != 0 ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal;
}

// glColor3f of the switch at 0x5af368 (the table at 0x5af4f4); with a color above 10, whatever is there.
void SetLineColor(Render::SpriteBatch& sprites, std::int32_t color)
{
    const auto rgb = [&sprites](float red, float green, float blue)
    { sprites.SetColor(Color{red, green, blue, 1.0f}); };
    switch (color)
    {
    case TooltipWhite:
    case TooltipWhiteOnBlue:
    case TooltipWhiteOnRed:
    case TooltipWhiteOnTeal:
    case TooltipGreenOnRed:
        rgb(1.0f, 1.0f, 1.0f);
        return;
    case TooltipBlue:
        rgb(0.5f, 0.7f, 1.0f);
        return;
    case TooltipRed:
        rgb(1.0f, 0.2f, 0.1f);
        return;
    case TooltipGold:
        rgb(1.0f, 0.8f, 0.1f);
        return;
    case TooltipGreen:
        rgb(0.1f, 1.0f, 0.5f);
        return;
    case TooltipPurple:
        rgb(1.0f, 0.1f, 1.0f);
        return;
    case TooltipGray:
        rgb(0.4f, 0.4f, 0.4f);
        return;
    default:
        return;
    }
}

// 0x5af3d7..0x5af42c: the text at −1 (0x5af359) and the background of colors 5, 7, 8 and 9.
Render::Text::TextColors LineColors(std::int32_t color)
{
    switch (color)
    {
    case TooltipWhiteOnBlue:
        return {.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xff0000a0u}};
    case TooltipWhiteOnRed:
        return {.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xffa00000u}};
    case TooltipWhiteOnTeal:
        return {.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xff0066a0u}};
    case TooltipGreenOnRed:
        return {.text = Render::PackedColor{0xff00ff00u}, .background = Render::PackedColor{0xffc83c3cu}};
    default:
        return {.text = Render::PackedColor{0xffffffffu}};
    }
}

struct Columns
{
    std::int32_t first = 0;
    std::int32_t count = 0;
};

// 0x467060 in a box of `boxPixels` columns, for a text `cx` wide: mode 1 (0x467102..0x467119) puts the text at column 0
// of a box of exactly `boxPixels`: against its left edge; mode 2 (0x46711b..0x467132), at column (box − cx) / 2, with
// the box of Render::Text::CenterInBox; mode 3 (0x467134..0x467144), at column box − cx of a box of exactly
// `boxPixels`: against its right edge.
Columns ColumnsOf(std::int32_t mode, std::int32_t cx, std::int32_t boxPixels)
{
    if (mode == LeftAlignedMode)
        return {.first = 0, .count = boxPixels};
    if (mode == CenteredMode)
    {
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(boxPixels, cx);
        return {.first = -placed.textColumn, .count = placed.width};
    }
    return {.first = cx - boxPixels, .count = boxPixels};
}

// 0x465950(x, y, text, box, 0, mode, 0, 0x280) → 0x467060: a box of `boxPixels` columns starting at _ftol(x · rx),
// with the background (0x6c8e64) over all of it (ITextDrawer::DrawColumns, like the inventory title, Q-C710). Returns
// how far it moves down: cy / ry, half if it starts with '\n'.
double DrawLine(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                std::int32_t boxPixels, std::int32_t mode)
{
    const Core::PixelSize screen = context.sprites.Screen();
    const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, text);
    const Render::Text::TextStyle style{.font = context.hud.dcFont, .colors = context.hud.textColors};
    const Columns columns = ColumnsOf(mode, extent.width, boxPixels);
    context.text.DrawColumns(x, y, text, style, columns.first, columns.count);
    const double rows = static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(screen));
    return !text.empty() && text.front() == '\n' ? rows / 2.0 : rows;
}

struct TooltipMeasure
{
    float widest = 0.0f;
    std::int32_t full = 0;
    std::int32_t half = 0;
    std::int32_t cy = 0;
    std::int32_t count = 0;
};

// 0x5af0c5..0x5af139: the measure, up to the first empty line.
TooltipMeasure MeasureTheLines(Ui::GameHudContext& context, std::int32_t count)
{
    const TooltipLines& lines = context.hud.tooltip;
    TooltipMeasure measure{.count = count};
    for (std::int32_t i = 0; i < count; ++i)
    {
        const auto line = static_cast<std::size_t>(i);
        if (lines.text[line].empty())
        {
            measure.count = i;
            break;
        }
        context.hud.dcFont = FontOf(lines.bold[line]);
        const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, lines.text[line]);
        if (measure.widest < static_cast<float>(extent.width))
            measure.widest = static_cast<float>(extent.width);
        measure.cy = extent.height;
        if (lines.text[line].front() == '\n')
            ++measure.half;
        else
            ++measure.full;
    }
    return measure;
}

struct BoxPlace
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    float width = 0.0f;
    float height = 0.0f;
    std::int32_t boxPixels = 0; // the lines' box: (width − 2) · rx
};

// 0x5af139..0x5af1ef: the size and the left edge, on the screen of `screen`.
BoxPlace PlaceTheBox(Core::PixelSize screen, const TooltipMeasure& measure, std::int32_t x, std::int32_t y,
                     std::int32_t widthOverride)
{
    const double rx = Render::RatioX(screen);
    const double ry = Render::RatioY(screen);
    const auto height = static_cast<float>((static_cast<double>(measure.half) * static_cast<double>(measure.cy) * 0.5 +
                                            static_cast<double>(measure.full * measure.cy)) /
                                           (ry * static_cast<double>(LineHeightInverse)));
    double measured = static_cast<double>(measure.widest) / rx;
    if (widthOverride > 0)
        measured = static_cast<double>(widthOverride) / rx * 2.0;
    const auto width = static_cast<float>(measured + WidthMargin);
    std::int32_t left = Truncate(static_cast<double>(x) - static_cast<double>(width) * 0.5);
    if (left < 0)
        left = 0;
    const double right = screen.width > 0 ? static_cast<double>(screen.width) / rx : 0.0;
    if (static_cast<double>(left) + static_cast<double>(width) > right)
        left = Truncate(right - static_cast<double>(width) - 1.0);
    return {.left = left,
            .top = y,
            .width = width,
            .height = height,
            .boxPixels = Truncate((static_cast<double>(width) - TextBoxMargin) * rx)};
}

// A line that only moves down: half a line with '\n' and one with " ".
bool IsGap(const std::string& text)
{
    return text.front() == '\n' || text == " ";
}

double GapRows(Ui::GameHudContext& context, const std::string& text)
{
    const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, text);
    const double ry = Render::RatioY(context.sprites.Screen());
    return static_cast<double>(extent.height) / ry / (text.front() == '\n' ? 2.0 : 1.0);
}

float Below(float y, double down)
{
    return static_cast<float>(static_cast<double>(y) + down * static_cast<double>(LineAdvance));
}

// 0x5af2e0..0x5af4c5: the lines.
void DrawTheLines(Ui::GameHudContext& context, const BoxPlace& box, std::int32_t count, std::int32_t mode)
{
    const TooltipLines& lines = context.hud.tooltip;
    const auto textX = static_cast<float>(box.left + 1);
    auto textY = static_cast<float>(box.top);
    for (std::int32_t i = 0; i < count; ++i)
    {
        const auto line = static_cast<std::size_t>(i);
        const std::string& text = lines.text[line];
        context.hud.dcFont = FontOf(lines.bold[line]);
        double down = 0.0;
        if (IsGap(text))
        {
            down = GapRows(context, text);
        }
        else
        {
            const std::int32_t color = lines.colors[line];
            SetLineColor(context.sprites, color);
            context.hud.textColors = LineColors(color);
            down = DrawLine(context, Truncate(static_cast<double>(textX)), Truncate(static_cast<double>(textY)), text,
                            box.boxPixels, mode);
        }
        textY = Below(textY, down);
    }
}

// The kind of 0x5af090's color; with one above 10, the line above's, as glColor3f stays.
Ui::TooltipKind KindOf(std::int32_t color, Ui::TooltipKind above)
{
    return color >= TooltipWhite && color <= TooltipGray ? static_cast<Ui::TooltipKind>(color) : above;
}

// DrawTheLines without drawing: each drawn line's place into the view, leaving the DC as it leaves it.
void FillTheLines(Ui::GameHudContext& context, const BoxPlace& box, std::int32_t count, std::int32_t mode,
                  std::vector<Ui::TooltipLineView>& out)
{
    const TooltipLines& lines = context.hud.tooltip;
    const double ry = Render::RatioY(context.sprites.Screen());
    const auto textX = static_cast<float>(box.left + 1);
    auto textY = static_cast<float>(box.top);
    Ui::TooltipKind kind = Ui::TooltipKind::Normal;
    std::int32_t gap = 0;
    for (std::int32_t i = 0; i < count; ++i)
    {
        const auto line = static_cast<std::size_t>(i);
        const std::string& text = lines.text[line];
        context.hud.dcFont = FontOf(lines.bold[line]);
        double down = 0.0;
        if (IsGap(text))
        {
            down = GapRows(context, text);
            gap += text.front() == '\n' ? 1 : 2;
        }
        else
        {
            const std::int32_t color = lines.colors[line];
            kind = KindOf(color, kind);
            context.hud.textColors = LineColors(color);
            const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, text);
            const Columns columns = ColumnsOf(mode, extent.width, box.boxPixels);
            out.push_back({.text = Core::DecodeWindows1252(text),
                           .kind = kind,
                           .bold = lines.bold[line] != 0,
                           .left = Truncate(static_cast<double>(textX)),
                           .top = Truncate(static_cast<double>(textY)),
                           .firstColumn = columns.first,
                           .columns = columns.count,
                           .gap = std::exchange(gap, 0)});
            down = static_cast<double>(extent.height) / ry;
        }
        textY = Below(textY, down);
    }
}

// A line of the view, drawn as DrawTheLines draws the game's.
void DrawTheViewLine(Ui::GameHudContext& context, const Ui::TooltipLineView& line)
{
    const auto color = static_cast<std::int32_t>(line.kind);
    SetLineColor(context.sprites, color);
    const Render::Text::TextStyle style{.font = FontOf(line.bold ? 1 : 0), .colors = LineColors(color)};
    context.text.DrawColumns(line.left, line.top, Core::EncodeWindows1252Xp(line.text).value_or(std::string()), style,
                             line.firstColumn, line.columns);
}

void DrawTheView(Ui::GameHudContext& context, const Ui::TooltipView& view)
{
    context.sprites.SetBlend(BlendMode::Alpha);
    if (view.framed)
        Render::DrawTooltipFrame(context.sprites, view.left, view.top, view.width, view.height);
    for (const Ui::TooltipLineView& line : view.lines)
        DrawTheViewLine(context, line);
    // The cells are frameless boxes of their own in the original: each sets its blend again.
    context.sprites.SetBlend(BlendMode::Alpha);
    for (const Ui::TooltipLineView& cell : view.cells)
        DrawTheViewLine(context, cell);
}

Core::Expected<void, std::string> CheckTheBox(std::int32_t count, std::int32_t textMode)
{
    if (textMode != LeftAlignedMode && textMode != CenteredMode && textMode != RightAlignedMode)
        return Core::Unexpected(std::format("0x5af471: la caja de los tooltips con el modo {} de 0x467060", textMode));
    if (count > static_cast<std::int32_t>(TooltipLineCount))
        return Core::Unexpected(
            std::format("0x5af0c5: la caja de {} renglones lee más allá de los 30 (0x7879f80)", count));
    return {};
}

// What 0x5af090 leaves the batch with: white and no blending.
void LeaveTheBatch(Render::SpriteBatch& sprites)
{
    sprites.SetColor(Color{1.0f, 1.0f, 1.0f, 1.0f});
    sprites.SetBlend(BlendMode::Opaque);
}
} // namespace

Core::Expected<void, std::string> DrawTheTooltipBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                    std::int32_t count, std::int32_t widthOverride,
                                                    std::int32_t textMode, std::int32_t frame)
{
    if (auto checked = CheckTheBox(count, textMode); !checked.HasValue())
        return checked;
    Render::SpriteBatch& sprites = context.sprites;
    const TooltipMeasure measure = MeasureTheLines(context, count);
    const BoxPlace box = PlaceTheBox(sprites.Screen(), measure, x, y, widthOverride);
    sprites.SetBlend(BlendMode::Alpha);
    if (frame == 1)
        Render::DrawTooltipFrame(sprites, box.left, box.top, box.width, box.height);
    DrawTheLines(context, box, measure.count, textMode);
    LeaveTheBatch(sprites);
    return {};
}

Core::Expected<Ui::TooltipView, std::string> FillTheTooltip(Ui::GameHudContext& context, const TooltipBox& box)
{
    if (auto checked = CheckTheBox(box.count, box.mode); !checked.HasValue())
        return Core::Unexpected(checked.Error());
    const TooltipMeasure measure = MeasureTheLines(context, box.count);
    const BoxPlace place = PlaceTheBox(context.sprites.Screen(), measure, box.x, box.y, box.width);
    Ui::TooltipView view{.source = box.source,
                         .framed = box.framed,
                         .left = place.left,
                         .top = place.top,
                         .width = place.width,
                         .height = place.height,
                         .anchor = box.anchor};
    FillTheLines(context, place, measure.count, box.mode, view.lines);
    return view;
}

void ShowTheTooltip(Ui::GameHudContext& context, const Ui::TooltipView& view)
{
    const Ui::TooltipPorts* ports = context.tooltips;
    if (ports == nullptr || !ports->show || !ports->show(view, context.sprites.ActiveCanvas()))
        DrawTheView(context, view);
    LeaveTheBatch(context.sprites);
}

Core::Expected<void, std::string> PutTheTooltip(Ui::GameHudContext& context, const TooltipBox& box)
{
    const auto view = FillTheTooltip(context, box);
    if (!view.HasValue())
        return Core::Unexpected(view.Error());
    ShowTheTooltip(context, view.Value());
    return {};
}
} // namespace Client::Tooltips
