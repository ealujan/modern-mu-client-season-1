#include "Hud/GameTradeWindow.h"

#include "Hud/WarningPulse.h"
#include "Actors/ActorName.h"
#include "Core/Expected.h"
#include "Crt/SprintfFormat.h"
#include "Guild/GuildState.h"
#include "Kernel/ActorState.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/IGuildMarks.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Math/RoundedMath.h"
#include "Math/X87.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/PanelRegistry.h"
#include "Ui/ZenText.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::BlendMode;
using Render::Color;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Ui::WindowDrawing::DrawTheGridBoxes;
using Ui::WindowDrawing::DrawTheWindowBack;
using Ui::WindowDrawing::Quad;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// SelectObject on the text DC: the font the following texts measure and draw with.
void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font)
{
    context.hud.dcFont = font;
}

// 0x554180(x, y, text, 0, 0, 0): mode 1 with no limit, from x, with whatever font and colors are set.
void DrawText(Ui::GameHudContext& context, int x, int y, std::string_view text)
{
    context.text.Draw(x, y, text,
                      Render::Text::TextStyle{.font = context.hud.dcFont, .colors = context.hud.textColors});
}
constexpr std::size_t ZenText = Tables::Texts::ZenText;
// Trade (0x5f3b40): the 8 × 4 grids at the corner plus 15 (0x6b87bc) and 70 (0x6ba1b0) or 270 (0x6ba10c).
constexpr double TradeGridLeft = 15.0;
constexpr double OtherGridTop = 70.0;
constexpr double OwnGridTop = 270.0;
constexpr std::size_t TradeColumns = 8;
constexpr std::size_t TradeRows = 4;
} // namespace

namespace
{
// ---------------------------------------------------------------------------------------------------------------
// The trade window (0x5f3b40).

// The texts: 0x76cdab4 (the title), 0x76cdbe0, 0x76cdd0c and 0x76cde38 (the zen, OK and close helps), 0x76d811c and
// 0x76d8248 (the level and its format) and 0x76d8374, 0x76d7d98, 0x76d7ec4 and 0x76d7ff0 (the lines).
constexpr std::size_t TradeTitleText = 226;
constexpr std::size_t TradeMoneyHelpText = 227;
constexpr std::size_t TradeOkHelpText = Tables::Texts::ConfirmText;
constexpr std::size_t TradeCloseHelpText = Tables::Texts::CancelText;
constexpr std::size_t TradeLevelText = Tables::Texts::LevelText;
constexpr std::size_t TradeLevelFormatText = 369;
constexpr std::size_t TradeFirstLineText = 365;
constexpr std::size_t TradeSecondLineText = 366;
constexpr std::size_t TradeThirdLineText = 367;
// 0x5f3b68: the corner, which the draw sets.
constexpr std::int32_t TradeWindowX = 0x104;
constexpr std::int32_t TradeWindowY = 0;
// 0x5ee220 with 1: Interface\Trading_line.jpg (0x117), 190 × 10 at y + 225 (0x6ba640).
constexpr double TradingLineTop = 225.0;
// The 24 × 24 buttons (0x6b8800) with du = dv = 0.75: the other's OK at (140, 185), zen at (26, 390), the own OK at
// (97, 390) and close at (137, 390). The help goes 13 above.
constexpr float ButtonSize = 24.0f;
constexpr float ButtonUv = 0.75f;
constexpr double OtherOkLeft = 140.0;
constexpr double OtherOkTop = 185.0;
constexpr double MoneyButtonLeft = 26.0;
constexpr double OwnOkLeft = 97.0;
constexpr double CloseLeft = 137.0;
constexpr double FootTop = 390.0;
constexpr int HelpAbove = 13;
// Interface\accept_box01.jpg and accept_box02.jpg (0x61ae60): the OK without and with the mark.
constexpr std::uint16_t OkOffSlot = 0x122;
constexpr std::uint16_t OkOnSlot = 0x123;
// Money_01 and Money_02, Item_Money and exit_01.
constexpr std::uint16_t MoneySlot = 0x110;
constexpr std::uint16_t MoneyPressedSlot = 0x111;
constexpr std::uint16_t MoneyBoxSlot = 0x10f;
constexpr std::uint16_t CloseSlot = 0x118;
constexpr std::uint16_t TradingLineSlot = 0x117;
// The zen boxes: 113 × 18 with du = 0.8828125 and dv = 0.5625 at (50, 160) and (50, 360); the text 30 to the left and
// the amount 10 to the right, 2 down.
constexpr double MoneyBoxLeft = 50.0;
constexpr double OtherMoneyTop = 160.0;
constexpr double OwnMoneyTop = 360.0;
// The arrow (CursorSitDown, 9), 15 × 24 from v = 0.4, at (x + 140, y + 28 + sin(T · 0.01)), in (1, 0.86, 0.58).
constexpr std::uint16_t ArrowSlot = 9;
constexpr std::int32_t ArrowTop = 0x1c;
constexpr float ArrowBob = 0.01f;
constexpr Color ArrowColor{1.0f, 0.86f, 0.58f, 1.0f};

void TradeQuad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y)
{
    Quad(sprites, slot, x, y, ButtonSize, ButtonSize, ButtonUv, ButtonUv);
}

float TradePlace(std::int32_t corner, double offset)
{
    return F32(static_cast<double>(corner) + offset);
}

// 0x5f3e0b..0x5f3ecf and its copies: with the mouse over the button, the normal font and the help at
// (_ftol(x), _ftol(y) − 13), with whatever colors are set.
Core::Expected<void, std::string> TradeHelp(Ui::GameHudContext& context, float x, float y, std::size_t help,
                                            std::string_view where)
{
    SelectFont(context, FontKind::Normal);
    auto text = TextOf(context, help, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    DrawText(context, Truncate(static_cast<double>(x)), Truncate(static_cast<double>(y)) - HelpAbove, text.Value());
    return {};
}

// 0x5f40cd..0x5f428b: the zen box with "Zen" and the amount in thousands, colored by how much it is.
Core::Expected<void, std::string> DrawTradeMoney(Ui::GameHudContext& context, float x, float y, std::uint32_t zen)
{
    Quad(context.sprites, MoneyBoxSlot, x, y, 113.0f, 18.0f, 0.8828125f, 0.5625f);
    const std::int32_t textY = Truncate(static_cast<double>(y)) + 2;
    const std::int32_t textX = Truncate(static_cast<double>(x));
    auto label = TextOf(context, ZenText, "0x5f415d");
    if (!label.HasValue())
        return Core::Unexpected(label.Error());
    DrawText(context, textX - 30, textY, label.Value());
    context.hud.textColors.text = Ui::ZenColor(zen);
    DrawText(context, textX + 10, textY, Ui::FormatZen(zen));
    return {};
}

// 0x5f4507..0x5f4573: the floor of the other's level and its color.
std::pair<std::int32_t, Render::PackedColor> LevelBracket(std::int32_t level)
{
    if (level >= 300)
        return {300, Render::PackedColor{0xffff99ffu}};
    if (level >= 200)
        return {200, Render::PackedColor{0xffffe6d2u}};
    if (level >= 100)
        return {100, Render::PackedColor{0xff18c900u}};
    if (level >= 50)
        return {50, Render::PackedColor{0xff0096ffu}};
    return {10, Render::PackedColor{0xff0000ffu}};
}

// 0x5f3bf9..0x5f3c8a (CL9 milestone 8): the 2000 entries of the guild table (0x787aa48, 0x58 bytes each) whose key is
// not −1 and equals the other's guild's (0x6c9324, the one the 37 brings) upload their mark (0x5f16a0(i, 0)), draw it
// with 0x22 at (x − 32, y + 40), 32 × 32, and write the name (+0xd) at (x, y + 30) with 0x554240, which calls 0x465950
// like 0x554180 without the box (*static*), with the font and colors left by what came before.
Core::Expected<void, std::string> DrawTheOthersGuild(Ui::GameHudContext& context, const Guild::GuildState& guild,
                                                     std::int32_t x, std::int32_t y)
{
    constexpr float MarkLeft = 32.0f;
    constexpr float MarkTop = 40.0f;
    constexpr float MarkSize = 32.0f;
    constexpr std::int32_t NameTop = 0x1e;
    const std::int32_t other = context.world.Trade().otherGuild;
    for (std::size_t index = 0; index < Kernel::GuildTableSize; ++index)
    {
        const Kernel::GuildTableEntry& entry = guild.table[index];
        if (entry.key == -1 || entry.key != other)
            continue;
        if (context.guildMarks == nullptr)
            return Core::Unexpected(std::string("0x5f3c10: la marca del gremio (0x5f16a0) sin la tabla de las marcas"));
        auto slot = context.guildMarks->Upload(guild, static_cast<std::int32_t>(index), false);
        if (!slot.HasValue())
            return Core::Unexpected(std::move(slot).Error());
        Quad(context.sprites, slot.Value().value, F32(static_cast<double>(x) - static_cast<double>(MarkLeft)),
             F32(static_cast<double>(y) + static_cast<double>(MarkTop)), MarkSize, MarkSize, 1.0f, 1.0f);
        const auto end = std::ranges::find(entry.guildName, '\0');
        DrawText(context, x, y + NameTop,
                 std::string_view(entry.guildName.data(), static_cast<std::size_t>(end - entry.guildName.begin())));
    }
    return {};
}

// The other's name (0x78aba1c, ten bytes and the 0 the 37 sets), up to the first 0.
std::string_view NameUntilZero(std::span<const std::byte> name)
{
    const auto end = std::ranges::find(name, std::byte{0});
    return {reinterpret_cast<const char*>(name.data()), static_cast<std::size_t>(end - name.begin())};
}

// 0x5f3d04..0x5f40c9: the other's OK, zen, the own OK and close, with their helps.
Core::Expected<void, std::string> DrawTheTradeButtons(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    Render::SpriteBatch& sprites = context.sprites;
    Kernel::HudState& hud = context.hud;
    const Kernel::TradeState& trade = context.world.Trade();
    // 0x5f3d04..0x5f3d9e: the other's OK, red while 0x78abac4 is above 0.
    const Color okColor = trade.field78abac4 > 0 ? Color{1.0f, 0.0f, 0.0f, 1.0f} : White;
    sprites.SetColor(okColor);
    TradeQuad(sprites, trade.otherOk == 0 ? OkOffSlot : OkOnSlot, TradePlace(x, OtherOkLeft),
              TradePlace(y, OtherOkTop));
    sprites.SetColor(White);
    // 0x5f3da9..0x5f3ecf: zen, Money_02 with the left button down, and its help.
    hud.textColors =
        TextColors{.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xff000000u}};
    const float footY = TradePlace(y, FootTop);
    const float moneyX = TradePlace(x, MoneyButtonLeft);
    TradeQuad(sprites, MoneySlot, moneyX, footY);
    if (Ui::WindowDrawing::MouseInSquare(context, moneyX, footY, ButtonSize))
    {
        if (context.leftDown)
            TradeQuad(sprites, MoneyPressedSlot, moneyX, footY);
        if (auto help = TradeHelp(context, moneyX, footY, TradeMoneyHelpText, "0x5f3eb0"); !help.HasValue())
            return help;
    }
    // 0x5f3ed3..0x5f3ff4: the own OK, red while it waits (0x78abac8), and its help.
    const float okX = TradePlace(x, OwnOkLeft);
    sprites.SetColor(trade.okWait > 0 ? Color{1.0f, 0.0f, 0.0f, 1.0f} : White);
    TradeQuad(sprites, trade.ownOk == 0 ? OkOffSlot : OkOnSlot, okX, footY);
    sprites.SetColor(White);
    if (Ui::WindowDrawing::MouseInSquare(context, okX, footY, ButtonSize))
    {
        if (auto help = TradeHelp(context, okX, footY, TradeOkHelpText, "0x5f3fd5"); !help.HasValue())
            return help;
    }
    // 0x5f3ff8..0x5f40c9: close and its help.
    const float closeX = TradePlace(x, CloseLeft);
    TradeQuad(sprites, CloseSlot, closeX, footY);
    if (Ui::WindowDrawing::MouseInSquare(context, closeX, footY, ButtonSize))
    {
        if (auto help = TradeHelp(context, closeX, footY, TradeCloseHelpText, "0x5f40aa"); !help.HasValue())
            return help;
    }
    return {};
}

Core::Expected<void, std::string> DrawTheTradeMoneys(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    Kernel::HudState& hud = context.hud;
    const Kernel::TradeState& trade = context.world.Trade();
    // 0x5f40cd..0x5f442b: the other's zen (0x78abab4) and the own (0x78abab8), in bold.
    hud.textColors =
        TextColors{.text = Render::PackedColor{0xff96dcffu}, .background = Render::PackedColor{0x80282828u}};
    const float moneyBoxX = TradePlace(x, MoneyBoxLeft);
    SelectFont(context, FontKind::Bold);
    if (auto other = DrawTradeMoney(context, moneyBoxX, TradePlace(y, OtherMoneyTop), trade.otherMoney);
        !other.HasValue())
        return other;
    hud.textColors.text = Render::PackedColor{0xff96dcffu};
    if (auto own = DrawTradeMoney(context, moneyBoxX, TradePlace(y, OwnMoneyTop), trade.ownMoney); !own.HasValue())
        return own;
    return {};
}

void DrawTheOthersNameAndArrow(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    Render::SpriteBatch& sprites = context.sprites;
    // 0x5f4430..0x5f447b: the other's name (0x78aba1c), in the big font.
    context.hud.textColors =
        TextColors{.text = Render::PackedColor{0xffffe6d2u}, .background = Render::PackedColor{0x80282828u}};
    SelectFont(context, FontKind::BigBold);
    DrawText(context, x + 0x14, y + 0x2d, NameUntilZero(context.world.Trade().otherName));
    // 0x5f4489..0x5f4505: the arrow that bobs next to the other's OK.
    sprites.SetColor(ArrowColor);
    const double bob = Math::RoundedSin(static_cast<double>(context.worldClock) * static_cast<double>(ArrowBob));
    sprites.Quad(Render::OriginalQuad{.slot = Render::TextureSlot{ArrowSlot},
                                      .x = TradePlace(x, OtherOkLeft),
                                      .y = F32(bob + static_cast<double>(y + ArrowTop)),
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
}

Core::Expected<void, std::string> DrawTheOthersLevel(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    // 0x5f4507..0x5f45d8: the other's level (0x78abab0, signed) by its floor, with text 369's format.
    const auto [floor, levelColor] = LevelBracket(static_cast<std::int32_t>(context.world.Trade().otherLevel));
    context.hud.textColors.text = levelColor;
    auto levelFormat = TextOf(context, TradeLevelFormatText, "0x5f4577");
    if (!levelFormat.HasValue())
        return Core::Unexpected(levelFormat.Error());
    const std::string level = Crt::Sprintf(levelFormat.Value(), floor);
    SelectFont(context, FontKind::Bold);
    auto levelLabel = TextOf(context, TradeLevelText, "0x5f45a8");
    if (!levelLabel.HasValue())
        return Core::Unexpected(levelLabel.Error());
    DrawText(context, x + 0x8c, y + 0x2d, levelLabel.Value());
    DrawText(context, x + 0x8c, y + 0x37, level);
    return {};
}

Core::Expected<void, std::string> DrawTheTradeFoot(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    Kernel::HudState& hud = context.hud;
    // 0x5f45dd..0x5f461e: the hero's published name.
    hud.textColors.text = Render::PackedColor{0xffffe6d2u};
    SelectFont(context, FontKind::Bold);
    const Kernel::ActorState& hero = context.world.Hero();
    DrawText(context, x + 0x14, y + 0xfa, Actors::HeroNameOf(hero));
    // 0x5f4623..0x5f470b: the pulsing warning and the three lines.
    hud.textColors.text = WarningPulseColor(context.worldClock);
    for (const auto& [text, left, top, where] :
         {std::tuple{TradeWarningText, 0x14, 0xb9, "0x5f4682"}, std::tuple{TradeFirstLineText, 0x2d, 0xb9, "0x5f46a8"},
          std::tuple{TradeSecondLineText, 0x14, 200, "0x5f46d9"},
          std::tuple{TradeThirdLineText, 0x14, 0xd7, "0x5f4704"}})
    {
        auto line = TextOf(context, text, where);
        if (!line.HasValue())
            return Core::Unexpected(line.Error());
        DrawText(context, x + left, y + top, line.Value());
        hud.textColors.text = Render::PackedColor{0xff96dcffu};
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheTradeWindow(Ui::GameHudContext& context, const Guild::GuildState& guild,
                                                     Ui::PanelRegistry& panels)
{
    if (!panels.IsOpen(Ui::TradePanel))
        return {};
    Render::SpriteBatch& sprites = context.sprites;
    Kernel::HudState& hud = context.hud;
    const Kernel::TradeState& trade = context.world.Trade();
    hud.tradeX = TradeWindowX;
    hud.tradeY = TradeWindowY;
    const std::int32_t x = hud.tradeX;
    const std::int32_t y = hud.tradeY;
    // 0x5f3b78: 0x5ee220(x, y, 1), the trade's background and line.
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    Quad(sprites, TradingLineSlot, static_cast<float>(x),
         F32(static_cast<double>(static_cast<float>(y)) + TradingLineTop), 190.0f, 10.0f, 0.7421875f, 0.625f);
    // 0x5f3b7d..0x5f3bda: the two grids' backgrounds (0x5e3660).
    const float gridLeft = TradePlace(x, TradeGridLeft);
    DrawTheGridBoxes(sprites, gridLeft, TradePlace(y, OtherGridTop), trade.otherGrid, TradeColumns, TradeRows);
    DrawTheGridBoxes(sprites, gridLeft, TradePlace(y, OwnGridTop), trade.ownGrid, TradeColumns, TradeRows);
    sprites.SetColor(White);
    if (auto drawn = DrawTheOthersGuild(context, guild, x, y); !drawn.HasValue())
        return drawn;
    sprites.SetColor(White);
    // 0x5f3ca1..0x5f3cff: the title in bold, centered at 120 · W / 640.
    SelectFont(context, FontKind::Bold);
    hud.textColors =
        TextColors{.text = Render::PackedColor{0xffdcdcdcu}, .background = Render::PackedColor{0xff141414u}};
    auto title = TextOf(context, TradeTitleText, "0x5f3cf8");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    Ui::WindowDrawing::DrawTitle(context, x + 0x23, y + 0xc, title.Value());
    if (auto buttons = DrawTheTradeButtons(context, x, y); !buttons.HasValue())
        return buttons;
    if (auto moneys = DrawTheTradeMoneys(context, x, y); !moneys.HasValue())
        return moneys;
    DrawTheOthersNameAndArrow(context, x, y);
    if (auto level = DrawTheOthersLevel(context, x, y); !level.HasValue())
        return level;
    return DrawTheTradeFoot(context, x, y);
}
} // namespace Client::Hud
