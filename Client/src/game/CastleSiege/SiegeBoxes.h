#pragma once

#include "Ui/Widget.h"

#include <cstdint>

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

// The minimap's panel from its corner (0x4125b0): the panel, its map, the zoom's button, what a click on the opacity
// takes, a commander's row (0 to 6) and an order (0 to 2) of the menu whose top is `menuTop` from the panel's.
inline constexpr std::int32_t SiegeMapSide = 128;
[[nodiscard]] constexpr Ui::Rect SiegePanelBox(int x, int y)
{
    return {.x = x, .y = y, .width = 151, .height = 173};
}
[[nodiscard]] constexpr Ui::Rect SiegeMapBox(int x, int y)
{
    return {.x = x + 23, .y = y + 45, .width = SiegeMapSide, .height = SiegeMapSide};
}
[[nodiscard]] constexpr Ui::Rect SiegeZoomBox(int x, int y)
{
    return {.x = x + 127, .y = y + 13, .width = 24, .height = 22};
}
[[nodiscard]] constexpr Ui::Rect SiegeOpacityBox(int x, int y)
{
    return {.x = x + 5, .y = y + 28, .width = 38, .height = 16};
}
[[nodiscard]] constexpr Ui::Rect SiegeRowBox(int x, int y, int row)
{
    return {.x = x + 3, .y = y + 49 + row * 17, .width = 19, .height = 18};
}
// The menu's top beside the row 1 to 7: the last two open higher.
[[nodiscard]] constexpr std::int32_t SiegeMenuTop(int row)
{
    const int rise = row == 6 ? 18 : row == 7 ? 36 : 0;
    return 54 + (row - 1) * 17 - 5 - rise;
}
[[nodiscard]] constexpr Ui::Rect SiegeOrderBox(int x, int y, int menuTop, int command)
{
    return {.x = x + 22, .y = y + menuTop + command * 18, .width = 30, .height = 18};
}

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
