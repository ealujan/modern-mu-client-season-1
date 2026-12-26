#include "Hud/GameTradeWindow.h"

#include "Actors/ActorName.h"
#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Guild/GuildState.h"
#include "Hud/TradeDrawing.h"
#include "Hud/TradeView.h"
#include "Hud/WarningPulse.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/IGuildMarks.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Math/RoundedMath.h"
#include "Math/X87.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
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
#include <optional>
#include <utility>

namespace Client::Hud
{
namespace
{
// ---------------------------------------------------------------------------------------------------------------
// The trade window (0x5f3b40).

using Math::F32;
using Render::Text::FontKind;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// The texts: 0x76cdab4 (the title), 0x76cdbe0, 0x76cdd0c and 0x76cde38 (the zen, OK and close helps), 0x76d811c and
// 0x76d8248 (the level and its format) and 0x76d8374, 0x76d7d98, 0x76d7ec4 and 0x76d7ff0 (the lines).
constexpr std::size_t ZenText = Tables::Texts::ZenText;
constexpr std::size_t TradeTitleText = 226;
constexpr std::size_t TradeMoneyHelpText = 227;
constexpr std::size_t TradeOkHelpText = Tables::Texts::ConfirmText;
constexpr std::size_t TradeCloseHelpText = Tables::Texts::CancelText;
constexpr std::size_t TradeLevelText = Tables::Texts::LevelText;
constexpr std::size_t TradeLevelFormatText = 369;
constexpr std::size_t TradeFirstLineText = 365;
constexpr std::size_t TradeSecondLineText = 366;
constexpr std::size_t TradeThirdLineText = 367;
// The arrow's top: y + 28 + sin(T · 0.01).
constexpr std::int32_t ArrowTop = 0x1c;
constexpr float ArrowBob = 0.01f;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// SelectObject on the text DC: the font the following texts measure and draw with.
void SelectFont(Ui::GameHudContext& context, FontKind font)
{
    context.hud.dcFont = font;
}

// A text of Text.bmd into the view, in UTF-8.
Core::Expected<void, std::string> FillText(const Ui::GameHudContext& context, std::size_t index, std::string_view where,
                                           std::string& into)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    into = Core::DecodeWindows1252(text.Value());
    return {};
}

// 0x5f4507..0x5f4573: the floor of the other's level.
std::int32_t LevelBracket(std::int32_t level)
{
    for (const std::int32_t floor : {300, 200, 100, 50})
    {
        if (level >= floor)
            return floor;
    }
    return 10;
}

// 0x5f3bf9..0x5f3c8a (CL9 milestone 8): the 2000 entries of the guild table (0x787aa48, 0x58 bytes each) whose key is
// not −1 and equals the other's guild's (0x6c9324, the one the 37 brings) upload their mark (0x5f16a0(i, 0)). The
// ported window draws it with 0x22 at (x − 32, y + 40), 32 × 32, and writes the name (+0xd) at (x, y + 30) with
// 0x554240, which calls 0x465950 like 0x554180 without the box (*static*), with the font and colors left by what came
// before.
Core::Expected<void, std::string> FillTheOthersGuild(Ui::GameHudContext& context, const Guild::GuildState& guild,
                                                     TradeView& view)
{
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
        const auto end = std::ranges::find(entry.guildName, '\0');
        const std::string_view name(entry.guildName.data(), static_cast<std::size_t>(end - entry.guildName.begin()));
        view.guilds.push_back({.mark = slot.Value(), .name = Core::DecodeWindows1252(name)});
    }
    return {};
}

// 0x5f3b7d..0x5f3cff: the grids' cells, the other's guild and the title, in bold.
Core::Expected<void, std::string> FillTheBack(Ui::GameHudContext& context, const Guild::GuildState& guild,
                                              TradeView& view)
{
    const Kernel::TradeState& trade = context.world.Trade();
    Ui::ItemMark inEffect = Ui::ItemMark::Normal;
    view.otherCells = Ui::GridCellsOf(trade.otherGrid, inEffect);
    view.ownCells = Ui::GridCellsOf(trade.ownGrid, inEffect);
    if (auto filled = FillTheOthersGuild(context, guild, view); !filled.HasValue())
        return filled;
    SelectFont(context, FontKind::Bold);
    context.hud.textColors = TradeTitleColors;
    auto title = TextOf(context, TradeTitleText, "0x5f3cf8");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    Ui::WindowDrawing::KeepTheTitleMeasure(context, title.Value());
    view.title = Core::DecodeWindows1252(title.Value());
    return {};
}

bool MouseOnTheButton(const Ui::GameHudContext& context, const Kernel::LayoutBox& box)
{
    const Kernel::HudState& hud = context.hud;
    return Ui::WindowDrawing::MouseInBox(context.mouse, F32(static_cast<double>(hud.tradeX) + box.left),
                                         F32(static_cast<double>(hud.tradeY) + box.top), box.width, box.height);
}

// 0x5f3e0b..0x5f3ecf and its copies: with the mouse over the button, the normal font and the help's text.
Core::Expected<void, std::string> FillTheHelp(Ui::GameHudContext& context, const Kernel::LayoutBox& box,
                                              std::size_t help, std::string_view where, Ui::HelpView& into)
{
    if (!MouseOnTheButton(context, box))
        return {};
    SelectFont(context, FontKind::Normal);
    into.shown = true;
    return FillText(context, help, where, into.text);
}

// 0x5f3d04..0x5f40c9: the other's OK (red while 0x78abac4 is above 0), zen (pressed with the left button down), the own
// OK (red while it waits, 0x78abac8) and close, with their helps.
Core::Expected<void, std::string> FillTheButtons(Ui::GameHudContext& context, const Kernel::TradeLayout& layout,
                                                 TradeView& view)
{
    const Kernel::TradeState& trade = context.world.Trade();
    view.otherOk = {.on = trade.otherOk != 0, .waiting = trade.field78abac4 > 0};
    context.hud.textColors = TradeButtonColors;
    view.moneyPressed = context.leftDown && MouseOnTheButton(context, layout.money);
    if (auto help = FillTheHelp(context, layout.money, TradeMoneyHelpText, "0x5f3eb0", view.moneyHelp);
        !help.HasValue())
        return help;
    view.ownOk = {.on = trade.ownOk != 0, .waiting = trade.okWait > 0};
    if (auto help = FillTheHelp(context, layout.ok, TradeOkHelpText, "0x5f3fd5", view.okHelp); !help.HasValue())
        return help;
    return FillTheHelp(context, layout.close, TradeCloseHelpText, "0x5f40aa", view.closeHelp);
}

// 0x5f40cd..0x5f442b: the other's zen (0x78abab4) and the own (0x78abab8), in bold, each in its amount's color.
Core::Expected<void, std::string> FillTheMoneys(Ui::GameHudContext& context, TradeView& view)
{
    Kernel::HudState& hud = context.hud;
    const Kernel::TradeState& trade = context.world.Trade();
    hud.textColors = TradeLineColors;
    SelectFont(context, FontKind::Bold);
    for (const auto& [zen, amount, kind] : {std::tuple{trade.otherMoney, &view.otherZen, &view.otherZenKind},
                                            std::tuple{trade.ownMoney, &view.ownZen, &view.ownZenKind}})
    {
        hud.textColors.text = TradeLineColors.text;
        if (auto label = FillText(context, ZenText, "0x5f415d", view.zenLabel); !label.HasValue())
            return label;
        hud.textColors.text = Ui::ZenColor(zen);
        *amount = Ui::FormatZen(zen);
        *kind = Ui::ZenKindOf(zen);
    }
    return {};
}

// 0x5f4430..0x5f4505: the other's name (0x78aba1c, ten bytes and the 0 the 37 sets), in the big font, and the arrow
// that bobs next to their OK.
void FillTheOthersName(Ui::GameHudContext& context, TradeView& view)
{
    context.hud.textColors = TradeNameColors;
    SelectFont(context, FontKind::BigBold);
    const std::span<const std::byte> name = context.world.Trade().otherName;
    const auto end = std::ranges::find(name, std::byte{0});
    view.otherName = Core::DecodeWindows1252(
        {reinterpret_cast<const char*>(name.data()), static_cast<std::size_t>(end - name.begin())});
    const double bob = Math::RoundedSin(static_cast<double>(context.worldClock) * static_cast<double>(ArrowBob));
    view.arrowTop = F32(bob + static_cast<double>(ArrowTop));
}

// 0x5f4507..0x5f45d8: the other's level (0x78abab0, signed) by its floor, with text 369's format.
Core::Expected<void, std::string> FillTheOthersLevel(Ui::GameHudContext& context, TradeView& view)
{
    view.levelBracket = LevelBracket(static_cast<std::int32_t>(context.world.Trade().otherLevel));
    context.hud.textColors.text = TradeLevelColor(view.levelBracket);
    auto format = TextOf(context, TradeLevelFormatText, "0x5f4577");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    view.level = Core::DecodeWindows1252(Crt::Sprintf(format.Value(), view.levelBracket));
    SelectFont(context, FontKind::Bold);
    return FillText(context, TradeLevelText, "0x5f45a8", view.levelLabel);
}

// 0x5f45dd..0x5f470b: the hero's published name, the pulsing warning and the three lines.
Core::Expected<void, std::string> FillTheFoot(Ui::GameHudContext& context, TradeView& view)
{
    Kernel::HudState& hud = context.hud;
    hud.textColors.text = TradeNameColors.text;
    SelectFont(context, FontKind::Bold);
    view.heroName = Core::DecodeWindows1252(Actors::HeroNameOf(context.world.Hero()));
    view.pulseAlpha = WarningPulseAlpha(context.worldClock);
    hud.textColors.text = WarningPulseColor(view.pulseAlpha);
    for (const auto& [text, into, where] : {std::tuple{TradeWarningText, &view.warning, "0x5f4682"},
                                            std::tuple{TradeFirstLineText, &view.lines[0], "0x5f46a8"},
                                            std::tuple{TradeSecondLineText, &view.lines[1], "0x5f46d9"},
                                            std::tuple{TradeThirdLineText, &view.lines[2], "0x5f4704"}})
    {
        if (auto line = FillText(context, text, where, *into); !line.HasValue())
            return line;
        hud.textColors.text = TradeLineColors.text;
    }
    return {};
}

// The window's reads and the DC's writes, in the ported drawing's order.
Core::Expected<void, std::string> FillTheTrade(Ui::GameHudContext& context, const Guild::GuildState& guild,
                                               const Kernel::TradeLayout& layout, TradeView& view)
{
    if (auto back = FillTheBack(context, guild, view); !back.HasValue())
        return back;
    if (auto buttons = FillTheButtons(context, layout, view); !buttons.HasValue())
        return buttons;
    if (auto moneys = FillTheMoneys(context, view); !moneys.HasValue())
        return moneys;
    FillTheOthersName(context, view);
    if (auto level = FillTheOthersLevel(context, view); !level.HasValue())
        return level;
    return FillTheFoot(context, view);
}

void WriteTheCorner(Kernel::HudState& hud, const Kernel::LayoutBox& window)
{
    hud.tradeX = window.left;
    hud.tradeY = window.top;
}
} // namespace

Core::Expected<void, std::string> DrawTheTradeWindow(Ui::GameHudContext& context, const Guild::GuildState& guild,
                                                     Ui::PanelRegistry& panels, const TradePorts* ports)
{
    if (!panels.IsOpen(Ui::TradePanel))
        return {};
    Kernel::HudState& hud = context.hud;
    Kernel::TradeLayout& layout = hud.tradeLayout;
    WriteTheCorner(hud, layout.window);
    const Render::Text::TextStyle entry{.font = hud.dcFont, .colors = hud.textColors};
    TradeView view;
    if (auto filled = FillTheTrade(context, guild, layout, view); !filled.HasValue())
        return filled;
    if (ports == nullptr || !ports->show)
        DrawTheTradeView(context, view, layout, entry);
    else if (const std::optional<Kernel::TradeLayout> placed = ports->show(view))
        layout = *placed;
    WriteTheCorner(hud, layout.window);
    // What the ported window left for the next piece: white, in the blend it found (with its alpha test and texture).
    context.sprites.SetColor(White);
    context.sprites.SetBlend(context.sprites.Blend());
    return {};
}
} // namespace Client::Hud
