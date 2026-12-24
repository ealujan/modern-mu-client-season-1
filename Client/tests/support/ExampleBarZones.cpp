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
    {.name = "life", .left = 8, .top = 443, .right = 200, .bottom = 455},
    {.name = "mana", .left = 8, .top = 459, .right = 200, .bottom = 471},
    {.name = "ag", .left = 344, .top = 459, .right = 464, .bottom = 471},
    {.name = "party", .left = 474, .top = 447, .right = 496, .bottom = 469},
    {.name = "character", .left = 500, .top = 447, .right = 522, .bottom = 469},
    {.name = "inventory", .left = 526, .top = 447, .right = 548, .bottom = 469},
    {.name = "commands", .left = 552, .top = 447, .right = 574, .bottom = 469},
    {.name = "commandsHelp", .left = 552, .top = 447, .right = 574, .bottom = 469},
}};

constexpr std::array<std::string_view, 6> KeptZones{"quickSlot", "skill",     "friends",
                                                    "guild",     "skillList", "ravenOrder"};
} // namespace

std::vector<OriginalBarZone> ExampleBarZones(const Hud::BarView& view)
{
    std::vector<OriginalBarZone> zones(MovedZones.begin(), MovedZones.end());
    std::ranges::copy_if(OriginalBarZones(view), std::back_inserter(zones), [](const OriginalBarZone& zone)
                         { return std::ranges::find(KeptZones, zone.name) != KeptZones.end(); });
    return zones;
}
} // namespace Client::Tests
