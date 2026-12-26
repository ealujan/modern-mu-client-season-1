#include "Hud/PersonalShopDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/PersonalShopView.h"
#include "Hud/WarningPulse.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Render::BlendMode;
using Render::Color;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Render::Text::TextStyle;
using Ui::WindowDrawing::Quad;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::size_t GridColumns = 8;
// The title, centered at 120 · W / 640.
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
constexpr std::uint32_t TitleBox = 120;
// 0x5f310f..0x5f318a: the own shop's strip, untextured (0x621aa0), 150 wide at (x + 0x14, y + 0x30), its text 2 lower;
// glColor4f(0.1, 0.8, 0.1, 0.6) with the shop open and (0.6, 0, 0, 0.8) otherwise.
constexpr std::int32_t StatusLeft = 0x14;
constexpr std::int32_t StatusTop = 0x30;
constexpr std::int32_t StatusTextTop = 0x32;
constexpr float StatusWidth = 150.0f;
constexpr Color OpenStatusColor{0.1f, 0.8f, 0.1f, 0.6f};
constexpr Color ClosedStatusColor{0.6f, 0.0f, 0.0f, 0.8f};
// 0x554180's boxes: 150 · W / 640 the strip and the title, 52 · W / 640 the buttons.
constexpr std::uint32_t StatusBox = 150;
constexpr std::uint32_t ButtonBox = 52;
// 0x5f3238: Item_Money (0x10f) under the shop's title, with du = 0.8828125 and dv = 0.5625; the title 7 down.
constexpr std::uint16_t MoneyBoxSlot = 0x10f;
constexpr std::int32_t NameTextDown = 7;
// 0x5f33ac: the buttons, text_button (0x659) with du = 0.875 and dv = 0.75, their text 2 to the right and 7 down.
constexpr std::uint16_t TextButtonSlot = 0x659;
constexpr float TextButtonDu = 0.875f;
constexpr float TextButtonDv = 0.75f;
constexpr std::int32_t ButtonTextRight = 2;
constexpr std::int32_t ButtonTextDown = 7;
// 0x5f34fe..0x5f37df: the pulsing warning, the five lines and the two pulsing ones.
constexpr std::int32_t LinesLeft = 0x1e;
constexpr std::int32_t WarningTop = 0xe6;
constexpr std::int32_t LinesTop = 0xf5;
constexpr std::int32_t PulsingLinesTop = 0x14a;
constexpr std::int32_t LineStep = 15;

struct Corner
{
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// The view's UTF-8 back in the bytes the game's letters draw.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string());
}

// 0x554180(x, y, text, 0, 0, 0): an empty text draws nothing.
void Draw(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, TextColors colors)
{
    const std::string bytes = BytesOf(text);
    if (!bytes.empty())
        context.text.Draw(x, y, bytes, TextStyle{.font = FontKind::Bold, .colors = colors});
}

// 0x554180(x, y, text, k · W / 640, 1, ·).
void DrawInBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, std::uint32_t width,
               TextColors colors)
{
    const std::string bytes = BytesOf(text);
    const std::int32_t box = Ui::WindowDrawing::BoxWidth(context, width);
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, FontKind::Bold, bytes, box);
    context.text.DrawColumns(x, y, bytes, TextStyle{.font = FontKind::Bold, .colors = colors}, -placed.textColumn,
                             placed.width);
}

// 0x5e3660 from the cells' kinds.
void DrawTheCells(Render::SpriteBatch& sprites, const std::vector<Ui::GridCell>& cells, float x, float y)
{
    for (std::size_t at = 0; at < cells.size(); ++at)
    {
        const float top = F32(static_cast<double>(static_cast<float>(at / GridColumns * 20)) + static_cast<double>(y));
        const float left = F32(static_cast<double>(static_cast<float>(at % GridColumns * 20)) + static_cast<double>(x));
        sprites.SetColor(Ui::ItemMarkColor(cells[at].mark));
        if (cells[at].filled)
            Quad(sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
        else
            Quad(sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
    }
}

// 0x5f310f..0x5f3233: the strip and its text. Ends with no blend.
void DrawTheStatus(Ui::GameHudContext& context, const PersonalShopView& view, const Corner& at)
{
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetColor(view.open ? OpenStatusColor : ClosedStatusColor);
    sprites.ColorQuad(static_cast<float>(at.x + StatusLeft), static_cast<float>(at.y + StatusTop), StatusWidth,
                      static_cast<float>(view.statusHeight));
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
    DrawInBox(context, at.x + StatusLeft, at.y + StatusTextTop, view.status, StatusBox, ShopStatusColors(view.open));
    sprites.SetBlend(BlendMode::Opaque);
}

// 0x5f3238..0x5f3351: Item_Money and the shop's title. Ends with no blend.
void DrawTheName(Ui::GameHudContext& context, const PersonalShopView& view, const Corner& at,
                 const Kernel::LayoutBox& box)
{
    Render::SpriteBatch& sprites = context.sprites;
    Quad(sprites, MoneyBoxSlot, static_cast<float>(at.x + box.left), static_cast<float>(at.y + box.top),
         static_cast<float>(box.width), static_cast<float>(box.height), 0.8828125f, 0.5625f);
    sprites.SetBlend(BlendMode::Alpha);
    DrawInBox(context, at.x + box.left, at.y + box.top + NameTextDown, view.name, StatusBox, ShopNameColors);
    sprites.SetBlend(BlendMode::Opaque);
}

void DrawTheButton(Ui::GameHudContext& context, const Corner& at, const Kernel::LayoutBox& box, std::string_view label,
                   TextColors colors)
{
    Quad(context.sprites, TextButtonSlot, static_cast<float>(at.x + box.left), static_cast<float>(at.y + box.top),
         static_cast<float>(box.width), static_cast<float>(box.height), TextButtonDu, TextButtonDv);
    DrawInBox(context, at.x + box.left + ButtonTextRight, at.y + box.top + ButtonTextDown, label, ButtonBox, colors);
}

// 0x5f34fe..0x5f37e2: the pulsing warning, the five lines and the last two pulsing. Ends with no blend.
void DrawTheLines(Ui::GameHudContext& context, const PersonalShopView& view, const Corner& at)
{
    const TextColors pulse{.text = WarningPulseColor(view.pulseAlpha), .background = ShopLineColors.background};
    Draw(context, at.x + LinesLeft, at.y + WarningTop, view.warning, pulse);
    if (view.linesShown)
    {
        std::int32_t top = at.y + LinesTop;
        for (const std::string& line : view.lines)
        {
            Draw(context, at.x + LinesLeft, top, line, ShopLineColors);
            top += LineStep;
        }
        top = at.y + PulsingLinesTop;
        for (const std::string& line : view.pulsingLines)
        {
            Draw(context, at.x + LinesLeft, top, line, pulse);
            top += LineStep;
        }
    }
    context.sprites.SetBlend(BlendMode::Opaque);
}
} // namespace

void DrawThePersonalShopView(Ui::GameHudContext& context, const PersonalShopView& view,
                             const Kernel::PersonalShopLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    const Corner at{layout.window.left, layout.window.top};
    Ui::WindowDrawing::DrawTheWindowBack(sprites, at.x, at.y);
    sprites.SetColor(White);
    DrawInBox(context, at.x + TitleLeft, at.y + TitleTop, view.title, TitleBox, ShopTitleColors);
    if (view.own)
        DrawTheStatus(context, view, at);
    DrawTheName(context, view, at, layout.title);
    DrawTheCells(sprites, view.cells, static_cast<float>(at.x + layout.grid.left),
                 static_cast<float>(at.y + layout.grid.top));
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
    if (view.own)
    {
        DrawTheButton(context, at, layout.open, view.openLabel, ShopButtonColors);
        DrawTheButton(context, at, layout.close, view.closeLabel,
                      {.text = view.open ? ShopButtonColors.text : ShopDisabledColor});
    }
    DrawTheLines(context, view, at);
}
} // namespace Client::Hud
