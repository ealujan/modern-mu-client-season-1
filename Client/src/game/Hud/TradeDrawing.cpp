#include "Hud/TradeDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/TradeView.h"
#include "Hud/WarningPulse.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"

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
using Math::Truncate;
using Render::Color;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Render::Text::TextStyle;
using Ui::WindowDrawing::Quad;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color WaitingColor{1.0f, 0.0f, 0.0f, 1.0f};
constexpr std::size_t GridColumns = 8;
// 0x5ee220 with 1: Interface\Trading_line.jpg (0x117), 190 × 10 at y + 225 (0x6ba640).
constexpr std::uint16_t TradingLineSlot = 0x117;
constexpr double TradingLineTop = 225.0;
// The title, centered at 120 · W / 640.
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
// The other's guild: the mark at (x − 32, y + 40), 32 × 32, and the name at (x, y + 30).
constexpr float MarkLeft = 32.0f;
constexpr float MarkTop = 40.0f;
constexpr float MarkSize = 32.0f;
constexpr std::int32_t GuildNameTop = 0x1e;
// The 24 × 24 buttons with du = dv = 0.75; the other's OK at (140, 185). The help goes 13 above its button.
constexpr float ButtonSize = 24.0f;
constexpr float ButtonUv = 0.75f;
constexpr double OtherOkLeft = 140.0;
constexpr double OtherOkTop = 185.0;
constexpr int HelpAbove = 13;
// Interface\accept_box01.jpg and accept_box02.jpg (0x61ae60): the OK without and with the mark.
constexpr std::uint16_t OkOffSlot = 0x122;
constexpr std::uint16_t OkOnSlot = 0x123;
// Money_01 and Money_02, Item_Money and exit_01.
constexpr std::uint16_t MoneySlot = 0x110;
constexpr std::uint16_t MoneyPressedSlot = 0x111;
constexpr std::uint16_t MoneyBoxSlot = 0x10f;
constexpr std::uint16_t CloseSlot = 0x118;
// The zen boxes: 113 × 18 with du = 0.8828125 and dv = 0.5625 at (50, 160) and (50, 360); the text 30 to the left and
// the amount 10 to the right, 2 down.
constexpr double MoneyBoxLeft = 50.0;
constexpr double OtherMoneyTop = 160.0;
constexpr double OwnMoneyTop = 360.0;
// The other's name, their level and the hero's name.
constexpr std::int32_t NameLeft = 0x14;
constexpr std::int32_t NameTop = 0x2d;
constexpr std::int32_t LevelLeft = 0x8c;
constexpr std::int32_t LevelTop = 0x37;
constexpr std::int32_t HeroTop = 0xfa;
// The arrow (CursorSitDown, 9), 15 × 24 from v = 0.4, at x + 140, in (1, 0.86, 0.58).
constexpr std::uint16_t ArrowSlot = 9;
constexpr Color ArrowColor{1.0f, 0.86f, 0.58f, 1.0f};
// The pulsing warning and the three lines.
constexpr std::int32_t WarningLeft = 0x14;
constexpr std::int32_t WarningTop = 0xb9;
constexpr std::int32_t FirstLineLeft = 0x2d;
constexpr std::int32_t SecondLineTop = 200;
constexpr std::int32_t ThirdLineTop = 0xd7;

struct Corner
{
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// fild of the corner's integer, fadd of the offset and fstp.
float Offset(std::int32_t corner, double offset)
{
    return F32(static_cast<double>(corner) + offset);
}

// The view's UTF-8 back in the bytes the game's letters draw.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string());
}

// 0x554180(x, y, text, 0, 0, 0).
void Draw(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, const TextStyle& style)
{
    context.text.Draw(x, y, BytesOf(text), style);
}

// 0x554180 in a window's title box (Ui::WindowDrawing::DrawTitle).
void DrawTheTitle(Ui::GameHudContext& context, const Corner& at, std::string_view text)
{
    const std::string bytes = BytesOf(text);
    const std::int32_t box = Ui::WindowDrawing::BoxWidth(context, std::uint32_t{120});
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, FontKind::Bold, bytes, box);
    context.text.DrawColumns(at.x + TitleLeft, at.y + TitleTop, bytes,
                             TextStyle{.font = FontKind::Bold, .colors = TradeTitleColors}, -placed.textColumn,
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

// 0x5f3b78..0x5f3c8a: the background and line, the two grids' cells and the other's guild.
void DrawTheBack(Ui::GameHudContext& context, const TradeView& view, const Kernel::TradeLayout& layout,
                 const TextStyle& entry)
{
    Render::SpriteBatch& sprites = context.sprites;
    const Corner at{layout.window.left, layout.window.top};
    Ui::WindowDrawing::DrawTheWindowBack(sprites, at.x, at.y);
    Quad(sprites, TradingLineSlot, static_cast<float>(at.x),
         F32(static_cast<double>(static_cast<float>(at.y)) + TradingLineTop), 190.0f, 10.0f, 0.7421875f, 0.625f);
    DrawTheCells(sprites, view.otherCells, Offset(at.x, layout.otherGrid.left), Offset(at.y, layout.otherGrid.top));
    DrawTheCells(sprites, view.ownCells, Offset(at.x, layout.ownGrid.left), Offset(at.y, layout.ownGrid.top));
    sprites.SetColor(White);
    for (const TradeGuildView& guild : view.guilds)
    {
        Quad(sprites, guild.mark.value, F32(static_cast<double>(at.x) - static_cast<double>(MarkLeft)),
             F32(static_cast<double>(at.y) + static_cast<double>(MarkTop)), MarkSize, MarkSize, 1.0f, 1.0f);
        Draw(context, at.x, at.y + GuildNameTop, guild.name, entry);
    }
    sprites.SetColor(White);
}

void TradeQuad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y)
{
    Quad(sprites, slot, x, y, ButtonSize, ButtonSize, ButtonUv, ButtonUv);
}

// A button's quad at its box, with its help's plain text above.
void DrawTheButton(Ui::GameHudContext& context, const Corner& at, const Kernel::LayoutBox& box, std::uint16_t slot,
                   std::uint16_t pressedSlot, bool pressed, const Ui::HelpView& help)
{
    const float left = Offset(at.x, box.left);
    const float top = Offset(at.y, box.top);
    const auto width = static_cast<float>(box.width);
    const auto height = static_cast<float>(box.height);
    Quad(context.sprites, slot, left, top, width, height, ButtonUv, ButtonUv);
    if (pressed)
        Quad(context.sprites, pressedSlot, left, top, width, height, ButtonUv, ButtonUv);
    if (help.shown)
        Draw(context, Truncate(static_cast<double>(left)), Truncate(static_cast<double>(top)) - HelpAbove, help.text,
             TextStyle{.font = FontKind::Normal, .colors = TradeButtonColors});
}

// 0x5f3d04..0x5f40c9: the other's OK, zen, the own OK and close, with their helps.
void DrawTheButtons(Ui::GameHudContext& context, const TradeView& view, const Kernel::TradeLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    const Corner at{layout.window.left, layout.window.top};
    sprites.SetColor(view.otherOk.waiting ? WaitingColor : White);
    TradeQuad(sprites, view.otherOk.on ? OkOnSlot : OkOffSlot, Offset(at.x, OtherOkLeft), Offset(at.y, OtherOkTop));
    sprites.SetColor(White);
    DrawTheButton(context, at, layout.money, MoneySlot, MoneyPressedSlot, view.moneyPressed, view.moneyHelp);
    sprites.SetColor(view.ownOk.waiting ? WaitingColor : White);
    // The color stays for the quad only: the help is a text.
    DrawTheButton(context, at, layout.ok, view.ownOk.on ? OkOnSlot : OkOffSlot, 0, false, view.okHelp);
    sprites.SetColor(White);
    DrawTheButton(context, at, layout.close, CloseSlot, 0, false, view.closeHelp);
}

// 0x5f40cd..0x5f428b: the zen box with "Zen" and the amount in thousands, colored by how much it is.
void DrawTheMoney(Ui::GameHudContext& context, const Corner& at, double boxTop, std::string_view label,
                  std::string_view amount, Ui::ZenKind kind)
{
    const float x = Offset(at.x, MoneyBoxLeft);
    const float y = Offset(at.y, boxTop);
    Quad(context.sprites, MoneyBoxSlot, x, y, 113.0f, 18.0f, 0.8828125f, 0.5625f);
    const std::int32_t textY = Truncate(static_cast<double>(y)) + 2;
    const std::int32_t textX = Truncate(static_cast<double>(x));
    Draw(context, textX - 30, textY, label, TextStyle{.font = FontKind::Bold, .colors = TradeLineColors});
    Draw(context, textX + 10, textY, amount,
         TextStyle{.font = FontKind::Bold,
                   .colors = {.text = Ui::ZenColorOf(kind), .background = TradeLineColors.background}});
}

// 0x5f4430..0x5f45d8: the other's name, the arrow that bobs next to their OK and their level.
void DrawTheOther(Ui::GameHudContext& context, const TradeView& view, const Corner& at)
{
    Render::SpriteBatch& sprites = context.sprites;
    Draw(context, at.x + NameLeft, at.y + NameTop, view.otherName,
         TextStyle{.font = FontKind::BigBold, .colors = TradeNameColors});
    sprites.SetColor(ArrowColor);
    sprites.Quad(Render::OriginalQuad{.slot = Render::TextureSlot{ArrowSlot},
                                      .x = Offset(at.x, OtherOkLeft),
                                      .y = Offset(at.y, static_cast<double>(view.arrowTop)),
                                      .width = 15.0f,
                                      .height = 24.0f,
                                      .u = 0.0f,
                                      .v = 0.4f,
                                      .du = 1.0f,
                                      .dv = 1.0f,
                                      .scaleSize = true,
                                      .scalePosition = true,
                                      .alpha = 0.0f});
    sprites.SetColor(White);
    const TextStyle level{
        .font = FontKind::Bold,
        .colors = {.text = TradeLevelColor(view.levelBracket), .background = TradeNameColors.background}};
    Draw(context, at.x + LevelLeft, at.y + NameTop, view.levelLabel, level);
    Draw(context, at.x + LevelLeft, at.y + LevelTop, view.level, level);
}

// 0x5f45dd..0x5f470b: the hero's name, the pulsing warning and the three lines.
void DrawTheFoot(Ui::GameHudContext& context, const TradeView& view, const Corner& at)
{
    Draw(context, at.x + NameLeft, at.y + HeroTop, view.heroName,
         TextStyle{.font = FontKind::Bold, .colors = TradeNameColors});
    Draw(context, at.x + WarningLeft, at.y + WarningTop, view.warning,
         TextStyle{.font = FontKind::Bold,
                   .colors = {.text = WarningPulseColor(view.pulseAlpha), .background = TradeLineColors.background}});
    const TextStyle line{.font = FontKind::Bold, .colors = TradeLineColors};
    Draw(context, at.x + FirstLineLeft, at.y + WarningTop, view.lines[0], line);
    Draw(context, at.x + WarningLeft, at.y + SecondLineTop, view.lines[1], line);
    Draw(context, at.x + WarningLeft, at.y + ThirdLineTop, view.lines[2], line);
}
} // namespace

void DrawTheTradeView(Ui::GameHudContext& context, const TradeView& view, const Kernel::TradeLayout& layout,
                      const TextStyle& entry)
{
    const Corner at{layout.window.left, layout.window.top};
    DrawTheBack(context, view, layout, entry);
    DrawTheTitle(context, at, view.title);
    DrawTheButtons(context, view, layout);
    DrawTheMoney(context, at, OtherMoneyTop, view.zenLabel, view.otherZen, view.otherZenKind);
    DrawTheMoney(context, at, OwnMoneyTop, view.zenLabel, view.ownZen, view.ownZenKind);
    DrawTheOther(context, view, at);
    DrawTheFoot(context, view, at);
}
} // namespace Client::Hud
