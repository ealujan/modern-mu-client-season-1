#pragma once

#include "Ui/Widget.h"

// The original's boxes of the siege's controls, in their canvas's units: what the game clicks and lights until each
// document's zones say otherwise (CastleSiegeState::siegeZones).
namespace Client::CastleSiege
{
// The weapon's and the gate's window (0x44ea60, 0x44ff00) and their close button.
inline constexpr Ui::Rect SiegeWindowBox{.x = 450, .y = 0, .width = 190, .height = 400};
inline constexpr Ui::Rect SiegeCloseBox{.x = 470, .y = 395, .width = 24, .height = 24};
inline constexpr Ui::Rect SiegeWeaponActionBox{.x = 470, .y = 330, .width = 150, .height = 48};
inline constexpr Ui::Rect SiegeGateActionBox{.x = 470, .y = 325, .width = 213, .height = 64};
// The battle skill's bar, its icon, its arrows and where the mouse shows its help.
inline constexpr Ui::Rect SiegeBarBox{.x = 0, .y = 0, .width = 128, .height = 32};
inline constexpr Ui::Rect SiegeIconBox{.x = 25, .y = 4, .width = 18, .height = 24};
inline constexpr Ui::Rect SiegeUpBox{.x = 43, .y = 4, .width = 13, .height = 11};
inline constexpr Ui::Rect SiegeDownBox{.x = 43, .y = 17, .width = 13, .height = 12};
inline constexpr Ui::Rect SiegeHelpBox{.x = 0, .y = 10, .width = 128, .height = 32};

// A weapon's choice: the three of mode 1 or the two of mode 2, and the big one at `index` = their count.
[[nodiscard]] constexpr Ui::Rect SiegeChoiceBox(int mode, int index)
{
    const bool catapult = mode == 1;
    if (index >= (catapult ? 3 : 2))
        return {.x = 500, .y = 200, .width = 90, .height = 64};
    return {
        .x = 470 + index * (catapult ? 58 : 95), .y = 140, .width = catapult ? 32 : 54, .height = catapult ? 32 : 42};
}
} // namespace Client::CastleSiege
