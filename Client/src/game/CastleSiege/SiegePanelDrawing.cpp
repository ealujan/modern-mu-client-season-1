#include "CastleSiege/SiegeBattleUi.h"

#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegePanelState.h"
#include "CastleSiege/SiegeView.h"
#include "CastleSiege/SiegeViewDrawing.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Math/RoundedMath.h"
#include "Models/LogicalAccess.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::CastleSiege
{
namespace
{
constexpr std::int32_t MapSize = 128;
constexpr std::int32_t MapInsetX = 23;
constexpr std::int32_t MapInsetY = 45;

// The size of an order's art, and of its atlas.
struct Metrics
{
    float width;
    float height;
    float atlasWidth = 16.0f;
};

// 0x410330, by the order. The jumps without a case keep their previous values.
std::optional<Metrics> MetricsOf(std::uint8_t order)
{
    if (order == 0)
        return Metrics{13.0f, 13.0f};
    if (order == 1)
        return Metrics{18.0f, 15.0f, 32.0f};
    if (order == 2)
        return Metrics{11.0f, 12.0f};
    return std::nullopt;
}

std::int32_t ReadCell(Kernel::ActorState& actor, Crt::CrtRandom& random, bool x, std::uint8_t& depth)
{
    const Models::LogicalAccess access(depth, random, Models::SmallLogicalCloseRandoms);
    return x ? actor.cellX : actor.cellY;
}
std::uint32_t SideOf(std::uint32_t flags, std::int32_t offsetY)
{
    for (const std::uint32_t side : {0x80000u, 0x400000u, 0x800000u, 0x40000u})
        if ((flags & side) == side)
            return side;
    // 0x40fcc3: without those four bits, it uses the offsetY DWORD that 0x40fc4b left at [ebp-8].
    return static_cast<std::uint32_t>(offsetY);
}

bool Inside(float x, float y, float left, float top, float width, float height)
{
    return left <= x && x <= left + width && top <= y && y <= top + height;
}

bool InMap(std::int32_t left, std::int32_t top)
{
    return Inside(static_cast<float>(left), static_cast<float>(top), 0.0f, 0.0f, MapSize, MapSize);
}

// A cell of the map, from its corner.
std::int32_t LeftOf(const SiegePanelState& panel, std::int32_t cellX)
{
    return cellX / panel.page - panel.offsetX;
}
std::int32_t TopOf(const SiegePanelState& panel, std::int32_t cellY)
{
    return (256 - cellY) / panel.page - panel.offsetY;
}

// 0x40f850: each actor's accesses happen even if its point ends outside the rectangle.
void FillTheActorDots(Ui::GameHudContext& context, const SiegePanelState& panel, std::uint8_t kind, std::uint32_t side,
                      std::vector<SiegeDotView>& dots)
{
    for (std::size_t index = 0; index + 1 < Kernel::ActorPoolSize; ++index)
    {
        Kernel::ActorState& actor = context.world.Actors()[index];
        if (!actor.alive || index == context.world.HeroIndex() ||
            (actor.kind != 1 && actor.kind != 2 && actor.kind != 4))
            continue;
        const bool friendly = (actor.flags78 & side) == side;
        const bool npc = actor.kind == 4 || (actor.kind == 2 && actor.type == 0x1a8);
        if (kind == 2 && friendly)
            continue;
        std::string look = "neutral";
        if (kind != 0)
            look = npc ? "npc" : friendly ? "amigo" : "enemigo";
        const auto x = ReadCell(actor, context.random, true, actor.cellXAccesses);
        const auto y = ReadCell(actor, context.random, false, actor.cellYAccesses);
        dots.push_back({.left = LeftOf(panel, x), .top = TopOf(panel, y), .kind = std::move(look)});
    }
}

// The hero's two cells, which place the map's window, then the actors' and the opacity's figure.
Core::Expected<void, std::string> FillTheMap(Ui::GameHudContext& context, SiegePanelState& panel, std::uint8_t kind,
                                             SiegePanelView& view)
{
    Kernel::ActorState& hero = context.world.Hero();
    const std::int32_t heroX = ReadCell(hero, context.random, true, context.cellXDepth) / panel.page;
    const std::int32_t heroY = (256 - ReadCell(hero, context.random, false, context.cellYDepth)) / panel.page;
    panel.offsetX = std::max(heroX - panel.page * 64, 0);
    panel.offsetY = std::clamp(heroY - panel.page * 64, 0, 128);
    const float scale = 256.0f / static_cast<float>(panel.page);
    view.shown = true;
    view.x = panel.x;
    view.y = panel.y;
    view.zoom = panel.page;
    view.alpha = panel.alpha;
    view.u = static_cast<float>(panel.offsetX) / scale;
    view.v = static_cast<float>(panel.offsetY) / scale;
    view.du = view.dv = static_cast<float>(panel.page) * 0.5f;
    FillTheActorDots(context, panel, kind, SideOf(hero.flags78, panel.offsetY), view.dots);
    view.dots.push_back({.left = heroX - panel.offsetX, .top = heroY - panel.offsetY, .kind = "heroe"});
    // 0x410261..0x410274: _ftol returns the low dword of an int64, also the 0 of NaN (Q-C186).
    constexpr double PercentScale = 100.0;
    const auto percentage = Math::OriginalFtolLow(static_cast<double>(panel.alpha) * PercentScale);
    if (!percentage)
        return Core::Unexpected(std::string("0x410274: el porcentaje del minimapa excede el contrato medido de _ftol"));
    view.percent = *percentage;
    return {};
}

SiegeMarkView MarkOf(std::int32_t left, std::int32_t top, std::int32_t number, std::int32_t order,
                     const Metrics& metrics)
{
    return {.left = left,
            .top = top,
            .number = number,
            .order = order,
            .du = (metrics.width - 1.0f) / metrics.atlasWidth,
            .dv = (metrics.height - 1.0f) / 16.0f};
}

// The marks inside the crop, each counting its flash down. `last` takes the measures of the last one with a case.
Core::Expected<void, std::string> FillTheMarks(SiegePanelState& panel, Metrics* last, std::vector<SiegeMarkView>& marks)
{
    // Locals of one call, not of each row.
    std::optional<Metrics> metrics;
    for (auto& status : panel.status)
    {
        if (status[3] == 3 || status[0] == 0 || status[0] >= 8)
            continue;
        const std::int32_t left = LeftOf(panel, status[1]);
        const std::int32_t top = TopOf(panel, status[2]);
        if (!InMap(left, top))
            continue;
        if (const auto own = MetricsOf(status[3]))
            metrics = own;
        if (metrics && last != nullptr)
        {
            last->width = metrics->width;
            last->height = metrics->height;
        }
        float flash = 1.0f;
        if (status[4] != 0)
        {
            flash =
                static_cast<float>(Math::RoundedSin(static_cast<double>(status[4]) * static_cast<double>(0.2f)) + 1.0);
            --status[4];
        }
        if (!metrics)
            return Core::Unexpected(std::string("0x410330/0x411600: la primera marca sin caso usa métricas del stack "
                                                "sin inicializar; falta el estado original para reconstruirlas"));
        SiegeMarkView mark = MarkOf(left, top, status[0], status[3], *metrics);
        mark.width = mark.height = 11.0f;
        mark.flash = flash;
        marks.push_back(mark);
    }
    return {};
}

// A member of a type above 2 keeps the color of the one before it.
void FillTheMembers(const SiegePanelState& panel, std::vector<SiegeDotView>& members)
{
    if (panel.membersHidden != 0)
        return;
    std::string look = "miembro-sin-color";
    for (const auto& member : panel.members)
    {
        if (member[0] == 0)
            look = "miembro";
        else if (member[0] == 1)
            look = "miembro-1";
        else if (member[0] == 2)
            look = "miembro-2";
        const std::int32_t left = LeftOf(panel, member[1]);
        const std::int32_t top = TopOf(panel, member[2]);
        if (InMap(left, top))
            members.push_back({.left = left, .top = top, .kind = look});
    }
}

// The order picked and not placed yet, under the mouse over the map. `size` takes its measures.
void FillTheOrderInHand(const Ui::GameHudContext& context, const SiegePanelState& panel, Metrics& size,
                        std::optional<SiegeMarkView>& inHand)
{
    const float x = static_cast<float>(context.mouse.x);
    const float y = static_cast<float>(context.mouse.y);
    if (panel.selected == 0 || panel.command == 3 ||
        !Inside(x, y, static_cast<float>(panel.x), static_cast<float>(panel.y + MapInsetY), 151.0f, MapSize))
        return;
    Metrics metrics{size.width, size.height};
    if (const auto own = MetricsOf(panel.command))
        metrics = *own;
    size.width = metrics.width;
    size.height = metrics.height;
    SiegeMarkView mark = MarkOf(context.mouse.x - (panel.x + MapInsetX), context.mouse.y - (panel.y + MapInsetY),
                                panel.selected, panel.command, metrics);
    mark.width = metrics.width;
    mark.height = metrics.height;
    mark.digitHeight = 10.0f;
    inHand = mark;
}

// The rows 6 and 7 open their menu higher.
void FillTheMenu(const Ui::GameHudContext& context, const SiegePanelState& panel, std::int32_t row,
                 SiegePanelView& view)
{
    view.menuShown = true;
    view.menuTop = 54 + (row - 1) * 17 - 5;
    if (row == 6)
        view.menuTop -= 18;
    else if (row == 7)
        view.menuTop -= 36;
    for (std::int32_t command = 0; command < 3; ++command)
        view.menuLit[static_cast<std::size_t>(command)] = Inside(
            static_cast<float>(context.mouse.x), static_cast<float>(context.mouse.y), static_cast<float>(panel.x + 22),
            static_cast<float>(panel.y + view.menuTop + command * 18), 30.0f, 18.0f);
}

void FillTheRows(const Ui::GameHudContext& context, const SiegePanelState& panel, const Metrics& size,
                 SiegePanelView& view)
{
    for (std::int32_t row = 1; row <= 7; ++row)
    {
        SiegeOrderRowView& line = view.rows[static_cast<std::size_t>(row - 1)];
        line.number = row;
        if (panel.selected != row)
            continue;
        line.chosen = true;
        line.width = size.width;
        line.height = size.height;
        line.du = size.width / 32.0f;
        line.dv = size.height / 32.0f;
        if (panel.command == 3)
            FillTheMenu(context, panel, row, view);
    }
}

// 0x410600: the members, the order in the hand, the marks and the rows.
Core::Expected<void, std::string> FillTheCommander(Ui::GameHudContext& context, SiegePanelState& panel,
                                                   SiegePanelView& view)
{
    view.commander = true;
    FillTheMembers(panel, view.members);
    Metrics size{19.0f, 18.0f};
    FillTheOrderInHand(context, panel, size, view.inHand);
    if (auto marks = FillTheMarks(panel, &size, view.marks); !marks.HasValue())
        return marks;
    FillTheRows(context, panel, size, view);
    return {};
}

Core::Expected<void, std::string> FillThePanel(Ui::GameHudContext& context, CastleSiegeState& castle,
                                               SiegePanelView& view)
{
    Ui::PanelRegistry panels(context.world, context.random);
    if (panels.IsOpen(Ui::AnyPanel) || !castle.siegePanelKind || castle.siegePanel.visible == 0)
        return {};
    // The changes the original makes while drawing last until the next frame.
    SiegePanelState& panel = castle.siegePanel;
    if (panel.page <= 0)
        return Core::Unexpected(std::string("0x40fba8: la escala del minimapa dividiría por cero o sería negativa"));
    const std::uint8_t kind = *castle.siegePanelKind;
    if (auto map = FillTheMap(context, panel, kind, view); !map.HasValue())
        return map;
    if (kind == 1)
        return FillTheMarks(panel, nullptr, view.marks);
    if (kind == 2)
        return FillTheCommander(context, panel, view);
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheBattlePanel(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    SiegePanelView view;
    if (auto filled = FillThePanel(context, castle, view); !filled.HasValue())
        return filled;
    DrawThePanelView(context, view);
    if (castle.siegePorts != nullptr && castle.siegePorts->show)
        static_cast<void>(castle.siegePorts->show(SiegeLayer::Panel, {.panel = &view}));
    return {};
}
} // namespace Client::CastleSiege
