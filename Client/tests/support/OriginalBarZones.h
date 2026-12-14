#pragma once

#include "Hud/BarView.h"
#include "Ui/Widget.h"

#include <span>
#include <string_view>
#include <vector>

// The bottom bar's zones as the ported code checks the mouse against them (bar Task 5's table): StepTheHudButtons,
// StepTheSkillBar, StepTheSkillList, StepThePetOrderButtons and StepTheQuickSlotClick for the clicks, and the fills of
// the orbs, the experience, the AG and the buttons for the helps. Kept as test data, so the check outlives the ported
// rectangles when the steps ask the bar's documents (Hud::BarPorts::inZone).
namespace Client::Tests
{
// A rectangle in the reference's units, as InRect and MouseIn take it: left and top in, right and bottom out.
struct OriginalBarZone
{
    std::string_view name;
    // -1 for a zone that is not one of a list.
    int index = -1;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

// Every zone of the table: the fixed ones and the three quick slots, one skillList zone for each skill of `view`'s
// list (none while it is closed), its index the skill's slot, and one ravenOrder zone for each of its raven's orders
// (none without the raven), its index the order's column.
[[nodiscard]] std::vector<OriginalBarZone> OriginalBarZones(const Hud::BarView& view);

// Whether `reference`, the game's mouse on the Hud canvas, is in a zone of that name, and of that index when it is 0
// or more.
[[nodiscard]] bool InOriginalBarZone(std::span<const OriginalBarZone> zones, std::string_view name, int index,
                                     Ui::Point reference);

// The bar's documents as the table, for the tests that drive the steps or the HUD without RmlUi: their zones are
// OriginalBarZones of the view last shown at Frente (or given to Show), at the game's mouse on the Hud canvas that
// `mouse` holds when they are asked. They draw nothing.
class OriginalBarPorts
{
public:
    explicit OriginalBarPorts(const Ui::Point& mouse);
    // The ports point at it.
    OriginalBarPorts(const OriginalBarPorts&) = delete;
    OriginalBarPorts& operator=(const OriginalBarPorts&) = delete;
    OriginalBarPorts(OriginalBarPorts&&) = delete;
    OriginalBarPorts& operator=(OriginalBarPorts&&) = delete;
    ~OriginalBarPorts() = default;

    // The zones of `view`'s list and raven's orders, as a draw that showed it leaves them.
    void Show(const Hud::BarView& view);
    [[nodiscard]] const Hud::BarPorts* Ports() const;

private:
    const Ui::Point& m_mouse;
    std::vector<OriginalBarZone> m_zones;
    Hud::BarPorts m_ports;
};
} // namespace Client::Tests
