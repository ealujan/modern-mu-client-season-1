#include "CastleSiege/SwitchHolders.h"

#include "CastleSiege/CastleBattleState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/OldWindowDrawParts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege
{
namespace
{
// 0x5a71af..0x5a71d9: the hero's zone, X in 150..200 and Y in 180..230 (JL and JG, edges inside).
constexpr std::uint8_t SwitchZoneLeft = 0x96;
constexpr std::uint8_t SwitchZoneRight = 0xc8;
constexpr std::uint8_t SwitchZoneTop = 0xb4;
constexpr std::uint8_t SwitchZoneBottom = 0xe6;
constexpr std::size_t SwitchHolderText = 1981; // 0x774e358
// 0x5a7207..0x5a7295: each half's side (+7) against the bits of the hero's +0x78.
constexpr std::array<std::pair<std::uint32_t, std::uint8_t>, 3> SwitchSides{
    {{std::uint32_t{0x80000}, std::uint8_t{2}},
     {std::uint32_t{0x400000}, std::uint8_t{3}},
     {std::uint32_t{0x800000}, std::uint8_t{4}}}};

using Holders = std::array<std::uint8_t, SwitchHoldersSize>;

// A sprintf %s on the object from `at`: up to the first 0. With none before the end of the 0x36 bytes, the original
// keeps reading the heap that follows (Q-C1403): std::nullopt.
std::optional<std::string> HolderText(const Holders& holders, std::size_t at)
{
    std::string text;
    for (std::size_t i = at; i < holders.size(); ++i)
    {
        if (holders[i] == 0)
            return text;
        text.push_back(static_cast<char>(holders[i]));
    }
    return std::nullopt;
}

// Half `half`'s line, with the holder's name only for the hero's side.
Core::Expected<std::string, std::string> HolderLine(const Ui::GameHudContext& context, const Holders& holders,
                                                    std::size_t half)
{
    const std::size_t base = half * SwitchHolderHalf;
    const std::uint8_t side = holders[base + HolderSideAt];
    const std::uint32_t flags = context.world.Hero().flags78;
    bool withName = false;
    for (const auto& [flag, sideOfFlag] : SwitchSides)
        withName = withName || ((flags & flag) == flag && side == sideOfFlag);
    auto title = Ui::TextOrError(context.texts, SwitchHolderText, "0x5a7227");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    const auto guild = HolderText(holders, base + HolderGuildAt);
    const auto name = withName ? HolderText(holders, base + HolderNameAt) : std::optional<std::string>{};
    if (!guild || (withName && !name))
        return Core::Unexpected(std::format("0x5a6fc0: el %s de la mitad {} del objeto de 0x5767924 no tiene un 0 "
                                            "antes del final de sus 0x36 bytes y sigue leyendo el heap (Q-C1403)",
                                            half));
    const auto number = static_cast<std::int32_t>(half + 1);
    // 0x6c9288, 0x6c9298 and 0x6c92a8 are the same text; 0x6c92b8, without the name.
    return withName ? Crt::Sprintf("%s%d / %s / %s", title.Value(), number, std::string_view(*guild),
                                   std::string_view(*name))
                    : Crt::Sprintf("%s%d / %s", title.Value(), number, std::string_view(*guild));
}

Core::Expected<void, std::string> FillTheHolders(Ui::GameHudContext& context, CastleSiegeState& castle,
                                                 SwitchHoldersView& view)
{
    auto& storage = castle.castleSiegeInfo;
    if (!storage)
        return {};
    // 0x5a6fdb..0x5a71aa: the hero's X (+0x41c) and Y (+0x420), each with its access to the protection table.
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    {
        const Models::LogicalAccess access(context.cellXDepth, context.random, Models::SmallLogicalCloseRandoms);
        x = context.world.Hero().cellX;
    }
    {
        const Models::LogicalAccess access(context.cellYDepth, context.random, Models::SmallLogicalCloseRandoms);
        y = context.world.Hero().cellY;
    }
    if (x < SwitchZoneLeft || x > SwitchZoneRight || y < SwitchZoneTop || y > SwitchZoneBottom)
    {
        // 0x5a730d: 0x4e05f0 frees the object.
        storage.reset();
        return {};
    }
    for (std::size_t half = 0; half < view.lines.size(); ++half)
    {
        // 0x5a71f0: JBE, the unsigned byte at 0.
        if ((*storage)[half * SwitchHolderHalf + HolderShownAt] == 0)
            continue;
        const auto line = HolderLine(context, *storage, half);
        if (!line.HasValue())
            return Core::Unexpected(line.Error());
        view.lines[half] = {.shown = true, .text = Core::DecodeWindows1252(line.Value())};
        // What each line's help (0x554340) leaves in the DC's colors.
        context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheSwitchHolders(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    SwitchHoldersView view;
    if (auto filled = FillTheHolders(context, castle, view); !filled.HasValue())
        return filled;
    if (castle.siegePorts == nullptr || !castle.siegePorts->show ||
        !castle.siegePorts->show(SiegeLayer::SwitchHolders, {.holders = &view}))
        return {};
    // What the help boxes left in the batch: white, textured and the blend they found.
    if (view.lines[0].shown || view.lines[1].shown)
    {
        Ui::OldDraw::WhiteWithTexture(context.sprites);
        context.sprites.SetBlend(context.sprites.Blend());
    }
    return {};
}
} // namespace Client::CastleSiege
