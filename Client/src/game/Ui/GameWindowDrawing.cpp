#include "Core/Windows1252.h"
#include "Ui/GameWindowDrawing.h"

#include "Core/PixelSize.h"
#include "Kernel/HudState.h"
#include "Ui/BoxedText.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Ui/GameHudContext.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <string_view>

namespace Client::Ui::WindowDrawing
{
namespace
{
// 0x5f0cd6..0x5f0cef: the title box's width, 120 · W / 640 unsigned.
constexpr std::uint32_t TitleBoxDesignWidth = 120;

} // namespace

// What 0x554180 and 0x5542f0 measure after drawing: GetTextExtentPoint32 with the DC's font, the width clipped to
// `limit` if positive and smaller, and both scaled to 640 × 480 (fdiv by rx and ry and _ftol).
void KeepTheMeasure(Ui::GameHudContext& context, std::string_view text, std::int32_t limit)
{
    Kernel::HudState& hud = context.hud;
    const Render::Text::TextExtent extent = context.text.Measure(hud.dcFont, text);
    std::int32_t width = extent.width;
    if (limit > 0 && width > limit)
        width = limit;
    const Core::PixelSize screen = context.sprites.Screen();
    hud.arrowsTextWidth = Render::Text::DesignX(width, screen);
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
}

void KeepTheTitleMeasure(Ui::GameHudContext& context, std::string_view text)
{
    KeepTheMeasure(context, text, BoxWidth(context, TitleBoxDesignWidth));
}

void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font)
{
    context.hud.dcFont = font;
}

std::int32_t BoxWidth(const Ui::GameHudContext& context, std::uint32_t designWidth)
{
    return static_cast<std::int32_t>(Render::PixelsFromReferenceX(designWidth, context.sprites.Screen()));
}

Ui::BoxedText CenteredText(Ui::GameHudContext& context, std::string_view bytes, std::int32_t box)
{
    Ui::BoxedText text{.text = Core::DecodeWindows1252(bytes)};
    if (bytes.empty() && box == 0)
        return text;
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, context.hud.dcFont, bytes, box);
    text.boxed = true;
    text.column = -placed.textColumn;
    text.width = placed.width;
    return text;
}

void LeaveTheCloseHelp(Ui::GameHudContext& context)
{
    // 0x554340 selects the normal font, which stays in the DC, and leaves the text white on a transparent background.
    SelectFont(context, Render::Text::FontKind::Normal);
    context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
}

bool MouseInSquare(const Ui::GameHudContext& context, float left, float top, float size)
{
    const auto x = static_cast<double>(static_cast<float>(context.mouse.x));
    const auto y = static_cast<double>(static_cast<float>(context.mouse.y));
    return static_cast<double>(left) <= x && x < static_cast<double>(left) + static_cast<double>(size) &&
           static_cast<double>(top) <= y && y < static_cast<double>(top) + static_cast<double>(size);
}

bool MouseInBox(const Ui::Point mouse, float left, float top, std::int32_t width, std::int32_t height)
{
    const auto x = static_cast<double>(mouse.x);
    const auto y = static_cast<double>(mouse.y);
    return static_cast<double>(left) <= x && x < static_cast<double>(left) + static_cast<double>(width) &&
           static_cast<double>(top) <= y && y < static_cast<double>(top) + static_cast<double>(height);
}
} // namespace Client::Ui::WindowDrawing
