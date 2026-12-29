#include "CastleSiege/SiegeBattleUi.h"

#include "Ui/FramePaint.h"
#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegePanelState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Math/Angles.h"
#include "Math/Ftol.h"
#include "Math/RoundedMath.h"
#include "Models/LogicalAccess.h"
#include "Render/SpriteVertex.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Render/BlendMode.h"
#include "Ui/WindowZones.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::CastleSiege
{
namespace
{
constexpr std::int32_t MapSize = SiegeMapSide;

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

// The game's angles start at the map's bottom and grow to its right. One that is not a number looks to the top.
std::int32_t TurnOnTheMap(float angle)
{
    if (!std::isfinite(angle))
        return 0;
    const double turn = std::fmod(static_cast<double>(angle) + Math::HalfTurnAsDouble, Math::FullTurnAsDouble);
    return static_cast<std::int32_t>(std::lround(turn < 0.0 ? turn + Math::FullTurnAsDouble : turn)) % Math::FullTurn;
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
    view.heroLeft = heroX - panel.offsetX;
    view.heroTop = heroY - panel.offsetY;
    view.heroTurn = TurnOnTheMap(hero.angles.z);
    view.dots.push_back({.left = view.heroLeft, .top = view.heroTop, .kind = "heroe"});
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

Ui::Rect Zone(const CastleSiegeState& castle, std::string_view zone, Ui::Rect original, int index = -1)
{
    return Ui::ZoneOr(castle.siegeZones.at(static_cast<std::size_t>(SiegeLayer::Panel)), zone, index, original);
}

bool Over(const Ui::GameHudContext& context, const Ui::Rect& box)
{
    return Inside(static_cast<float>(context.mouse.x), static_cast<float>(context.mouse.y), static_cast<float>(box.x),
                  static_cast<float>(box.y), static_cast<float>(box.width), static_cast<float>(box.height));
}

// The order picked and not placed yet, under the mouse over the map's height across the panel. `size` takes its
// measures.
void FillTheOrderInHand(const Ui::GameHudContext& context, const CastleSiegeState& castle, Metrics& size,
                        std::optional<SiegeMarkView>& inHand)
{
    const SiegePanelState& panel = castle.siegePanel;
    const Ui::Rect whole = Zone(castle, "panel", SiegePanelBox(panel.x, panel.y));
    const Ui::Rect map = Zone(castle, "mapa", SiegeMapBox(panel.x, panel.y));
    if (panel.selected == 0 || panel.command == 3 ||
        !Over(context, {.x = whole.x, .y = map.y, .width = whole.width, .height = MapSize}))
        return;
    Metrics metrics{size.width, size.height};
    if (const auto own = MetricsOf(panel.command))
        metrics = *own;
    size.width = metrics.width;
    size.height = metrics.height;
    SiegeMarkView mark =
        MarkOf(context.mouse.x - map.x, context.mouse.y - map.y, panel.selected, panel.command, metrics);
    mark.width = metrics.width;
    mark.height = metrics.height;
    mark.digitHeight = 10.0f;
    inHand = mark;
}

// The menu's zones are the ones of the row it was last shown for.
void FillTheMenu(const Ui::GameHudContext& context, CastleSiegeState& castle, std::int32_t row, SiegePanelView& view)
{
    SiegePanelState& panel = castle.siegePanel;
    view.menuShown = true;
    view.menuTop = SiegeMenuTop(row);
    for (std::int32_t command = 0; command < 3; ++command)
    {
        const Ui::Rect original = SiegeOrderBox(panel.x, panel.y, view.menuTop, command);
        view.menuLit[static_cast<std::size_t>(command)] =
            Over(context, panel.menuRow == row ? Zone(castle, "orden", original, command) : original);
    }
    panel.menuRow = static_cast<std::uint8_t>(row);
}

void FillTheRows(const Ui::GameHudContext& context, CastleSiegeState& castle, const Metrics& size, SiegePanelView& view)
{
    SiegePanelState& panel = castle.siegePanel;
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
            FillTheMenu(context, castle, row, view);
    }
    if (!view.menuShown)
        panel.menuRow = 0;
}

// 0x410600: the members, the order in the hand, the marks and the rows.
Core::Expected<void, std::string> FillTheCommander(Ui::GameHudContext& context, CastleSiegeState& castle,
                                                   SiegePanelView& view)
{
    SiegePanelState& panel = castle.siegePanel;
    view.commander = true;
    FillTheMembers(panel, view.members);
    Metrics size{19.0f, 18.0f};
    FillTheOrderInHand(context, castle, size, view.inHand);
    if (auto marks = FillTheMarks(panel, &size, view.marks); !marks.HasValue())
        return marks;
    FillTheRows(context, castle, size, view);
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
        return FillTheCommander(context, castle, view);
    return {};
}
// What the original leaves for the next piece: the last color it set, the rows' of a commander, else the last mark's,
// else the panel's white.
void LeaveTheColor(Ui::FramePaint& paint, const SiegePanelView& view)
{
    if (!view.shown)
        return;
    Render::Color color{1.0f, 1.0f, 1.0f, view.alpha};
    if (view.commander && !view.rows.back().chosen)
        color = {1.0f, 0.6f, 0.3f, view.alpha};
    else if (!view.commander && !view.marks.empty())
        color = {1.0f, view.marks.back().flash, view.marks.back().flash, 1.0f};
    paint.color = color;
}
} // namespace

std::string BlendKindOf(Render::BlendMode blend)
{
    if (blend == Render::BlendMode::Opaque)
        return "opaque";
    return blend == Render::BlendMode::Alpha ? "alpha" : "additive";
}

Core::Expected<void, std::string> DrawTheBattlePanel(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    SiegePanelView view;
    if (auto filled = FillThePanel(context, castle, view); !filled.HasValue())
        return filled;
    if (castle.siegePorts != nullptr && castle.siegePorts->show &&
        castle.siegePorts->show(SiegeLayer::Panel, {.panel = &view}))
        castle.siegeZones.at(static_cast<std::size_t>(SiegeLayer::Panel)).Drawn();
    LeaveTheColor(context.paint, view);
    return {};
}
} // namespace Client::CastleSiege
