#include "support/ExampleBarZones.h"

#include "Hud/BarView.h"
#include "support/OriginalBarZones.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <string_view>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::array<OriginalBarZone, 9> MovedZones{{
    {.name = "experience", .left = 8, .top = 432, .right = 572, .bottom = 441},
    {.name = "life", .left = 22, .top = 443, .right = 204, .bottom = 455},
    {.name = "mana", .left = 22, .top = 459, .right = 204, .bottom = 471},
    {.name = "ag", .left = 340, .top = 459, .right = 470, .bottom = 471},
    {.name = "party", .left = 474, .top = 447, .right = 496, .bottom = 469},
    {.name = "character", .left = 500, .top = 447, .right = 522, .bottom = 469},
    {.name = "inventory", .left = 526, .top = 447, .right = 548, .bottom = 469},
    {.name = "commands", .left = 552, .top = 447, .right = 574, .bottom = 469},
    {.name = "commandsHelp", .left = 552, .top = 447, .right = 574, .bottom = 469},
}};

constexpr std::array<std::string_view, 4> KeptZones{"quickSlot", "skill", "friends", "guild"};

// The skills' list, in rows from the bottom up, and the raven's orders on its last. In rows of 6, 3 past the chat's
// window, if they end before the first open window; else in rows of 5 that end 8 before the chat's, if they start on
// the screen; else in rows of 6 over the chat's, 4 from its left edge.
constexpr int PastTheChat = 3;
constexpr int WideColumns = 6;
constexpr int NarrowColumns = 5;
constexpr int BeforeTheChat = 168;
constexpr int InTheChat = 4;
constexpr int ListTop = 370;
constexpr int GameColumns = 20;
constexpr int CellWidth = 32;
constexpr int RowHeight = 46;

OriginalBarZone CellOf(std::string_view name, int index, int listLeft, int column, int row, int height)
{
    const int left = listLeft + column * CellWidth;
    const int top = ListTop - row * RowHeight;
    return {.name = name, .index = index, .left = left, .top = top, .right = left + CellWidth, .bottom = top + height};
}
} // namespace

std::vector<OriginalBarZone> ExampleBarZones(const Hud::BarView& view)
{
    std::vector<OriginalBarZone> zones(MovedZones.begin(), MovedZones.end());
    std::ranges::copy_if(OriginalBarZones(view), std::back_inserter(zones), [](const OriginalBarZone& zone)
                         { return std::ranges::find(KeptZones, zone.name) != KeptZones.end(); });
    if (!view.skillShown || !view.skillListOpen)
        return zones;
    const bool past = view.chatRight + PastTheChat + WideColumns * CellWidth <= view.worldRight;
    const bool before = !past && view.chatLeft - BeforeTheChat >= view.worldLeft;
    const int left =
        past ? view.chatRight + PastTheChat : (before ? view.chatLeft - BeforeTheChat : view.chatLeft + InTheChat);
    const int columns = before ? NarrowColumns : WideColumns;
    for (const Hud::BarSkill& skill : view.skillList)
    {
        const int place = skill.row * GameColumns + skill.column;
        zones.push_back(CellOf("skillList", skill.slot, left, place % columns, place / columns, 42));
    }
    const int over = (static_cast<int>(view.skillList.size()) + columns - 1) / columns;
    for (const Hud::BarSkill& order : view.ravenOrders)
        zones.push_back(CellOf("ravenOrder", order.column, left, order.column, over, 36));
    return zones;
}
} // namespace Client::Tests
