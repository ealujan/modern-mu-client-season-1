#include "support/ExampleBarZones.h"

#include "Hud/BarView.h"
#include "support/OriginalBarZones.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::array<OriginalBarZone, 15> BarZones{{
    {.name = "experience", .left = 10, .top = 435, .right = 52, .bottom = 477},
    {.name = "life", .left = 60, .top = 434, .right = 244, .bottom = 448},
    {.name = "mana", .left = 60, .top = 448, .right = 244, .bottom = 462},
    {.name = "ag", .left = 60, .top = 462, .right = 244, .bottom = 477},
    {.name = "skill", .left = 268, .top = 438, .right = 300, .bottom = 475},
    {.name = "quickSlot", .index = 0, .left = 310, .top = 444, .right = 335, .bottom = 469},
    {.name = "quickSlot", .index = 1, .left = 341, .top = 444, .right = 366, .bottom = 469},
    {.name = "quickSlot", .index = 2, .left = 372, .top = 444, .right = 397, .bottom = 469},
    {.name = "party", .left = 424, .top = 450, .right = 448, .bottom = 474},
    {.name = "character", .left = 459, .top = 450, .right = 483, .bottom = 474},
    {.name = "inventory", .left = 494, .top = 450, .right = 518, .bottom = 474},
    {.name = "commands", .left = 529, .top = 450, .right = 553, .bottom = 474},
    {.name = "commandsHelp", .left = 529, .top = 450, .right = 553, .bottom = 474},
    {.name = "friends", .left = 564, .top = 450, .right = 588, .bottom = 474},
    {.name = "guild", .left = 599, .top = 450, .right = 623, .bottom = 474},
}};

// The skills' list, in rows of 12 from the bottom up or of what fits up to the first open window, each in the middle
// over the hero's skill or, without the room, up to that window; and the raven's orders over the last.
constexpr int SkillMiddle = 284;
constexpr int MostColumns = 12;
constexpr int ListTop = 388;
// With the chat's field open, which covers the lowest row's place.
constexpr int ListTopOverTheField = 366;
constexpr int GameColumns = 20;
constexpr int CellWidth = 32;
constexpr int CellHeight = 36;
constexpr int RowHeight = 46;

OriginalBarZone CellAt(std::string_view name, int index, int left, int top)
{
    return {
        .name = name, .index = index, .left = left, .top = top, .right = left + CellWidth, .bottom = top + CellHeight};
}
} // namespace

std::vector<OriginalBarZone> ExampleBarZones(const Hud::BarView& view)
{
    std::vector<OriginalBarZone> zones(BarZones.begin(), BarZones.end());
    if (!view.skillShown || !view.skillListOpen)
        return zones;
    const auto skills = static_cast<int>(view.skillList.size());
    const int columns = std::min(view.worldRight / CellWidth, MostColumns);
    constexpr int Orders = 4;
    const int widest = std::max(std::min(skills, columns), view.ravenOrders.empty() ? 0 : Orders);
    const int middle = std::min(view.worldRight - widest * CellWidth / 2, SkillMiddle);
    const int lowest = view.chatFieldOpen ? ListTopOverTheField : ListTop;
    for (const Hud::BarSkill& skill : view.skillList)
    {
        const int place = skill.row * GameColumns + skill.column;
        const int row = place / columns;
        const int inTheRow = std::min(skills - row * columns, columns);
        zones.push_back(CellAt("skillList", skill.slot,
                               middle + (place % columns) * CellWidth - inTheRow * CellWidth / 2,
                               lowest - row * RowHeight));
    }
    const int over = (skills + columns - 1) / columns;
    for (const Hud::BarSkill& order : view.ravenOrders)
        zones.push_back(CellAt("ravenOrder", order.column, middle + (order.column - Orders / 2) * CellWidth,
                               lowest - over * RowHeight));
    return zones;
}
} // namespace Client::Tests
