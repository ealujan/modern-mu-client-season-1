#include "support/ExampleBarZones.h"

#include "Hud/BarView.h"
#include "support/OriginalBarZones.h"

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
    std::vector<OriginalBarZone> zones(BarZones.begin(), BarZones.end());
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
