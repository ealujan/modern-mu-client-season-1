#include "support/OriginalBarZones.h"

#include "Hud/BarView.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <vector>

namespace Client::Tests
{
namespace
{
// 0x5a03c3..0x5a05e5 (StepTheHudButtons), 0x40a5f6 and 0x5a9cb2 (the commands' and the guild's helps), 0x5a066c (the
// skill bar's button), 0x5a9881 and 0x5a9934 (the orbs), 0x5ac007 (the experience) and 0x5a8e7e (the AG).
constexpr std::array<OriginalBarZone, 12> FixedZones{{
    {.name = "commands", .left = 6, .top = 434, .right = 59, .bottom = 453},
    {.name = "commandsHelp", .left = 6, .top = 435, .right = 59, .bottom = 454},
    {.name = "guild", .left = 582, .top = 459, .right = 634, .bottom = 477},
    {.name = "friends", .left = 582, .top = 435, .right = 634, .bottom = 453},
    {.name = "party", .left = 348, .top = 452, .right = 372, .bottom = 476},
    {.name = "character", .left = 379, .top = 452, .right = 403, .bottom = 476},
    {.name = "inventory", .left = 410, .top = 452, .right = 434, .bottom = 476},
    {.name = "life", .left = 97, .top = 432, .right = 150, .bottom = 480},
    {.name = "mana", .left = 489, .top = 432, .right = 542, .bottom = 480},
    {.name = "experience", .left = 219, .top = 439, .right = 421, .bottom = 445},
    {.name = "ag", .left = 551, .top = 437, .right = 566, .bottom = 473},
    {.name = "skill", .left = 304, .top = 444, .right = 336, .bottom = 480},
}};

// 0x5a070e..0x5a1098: 32 × 42 in rows of 20 centered at 320, the first from y 370 and the second 52 higher.
OriginalBarZone ListZone(const Hud::BarSkill& skill, int width)
{
    const int left = (skill.column + 10) * 32 - width * 16;
    const int top = 370 - 52 * skill.row;
    return {.name = "skillList", .index = skill.slot, .left = left, .top = top, .right = left + 32, .bottom = top + 42};
}
} // namespace

std::vector<OriginalBarZone> OriginalBarZones(const Hud::BarView& view)
{
    std::vector<OriginalBarZone> zones(FixedZones.begin(), FixedZones.end());
    for (const Hud::BarSkill& skill : view.skillList)
        zones.push_back(ListZone(skill, view.skillListWidth));
    // 0x420e90: the raven's orders, 32 apart from 256, while the documents show them (the hero has the raven).
    for (const Hud::BarSkill& order : view.ravenOrders)
    {
        const int left = 256 + 32 * order.column;
        zones.push_back(
            {.name = "ravenOrder", .index = order.column, .left = left, .top = 330, .right = left + 32, .bottom = 366});
    }
    // 0x5a2b47..0x5a32dd: the three quick slots, 31 apart from 208.
    for (int slot = 0; slot < 3; ++slot)
    {
        const int left = 208 + 31 * slot;
        zones.push_back(
            {.name = "quickSlot", .index = slot, .left = left, .top = 452, .right = left + 20, .bottom = 472});
    }
    return zones;
}

bool InOriginalBarZone(std::span<const OriginalBarZone> zones, std::string_view name, int index, Ui::Point reference)
{
    return std::ranges::any_of(zones,
                               [name, index, reference](const OriginalBarZone& zone)
                               {
                                   return zone.name == name && (index < 0 || zone.index == index) &&
                                          zone.left <= reference.x && reference.x < zone.right &&
                                          zone.top <= reference.y && reference.y < zone.bottom;
                               });
}

OriginalBarPorts::OriginalBarPorts(const Ui::Point& mouse)
    : m_mouse(mouse), m_zones(OriginalBarZones(Hud::BarView{})),
      m_ports{.inZone = [this](std::string_view zone, int index)
              { return InOriginalBarZone(m_zones, zone, index, m_mouse); },
              .show =
                  [this](Hud::BarLayer layer, const Hud::BarView& view)
              {
                  if (layer == Hud::BarLayer::Frente)
                      Show(view);
              }}
{
}

void OriginalBarPorts::Show(const Hud::BarView& view)
{
    m_zones = OriginalBarZones(view);
}

const Hud::BarPorts* OriginalBarPorts::Ports() const
{
    return &m_ports;
}
} // namespace Client::Tests
