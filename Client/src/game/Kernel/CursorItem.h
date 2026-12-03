#pragma once

#include "Kernel/ItemState.h"

#include <cstdint>

namespace Client::Kernel
{
// 0x78ab9b8, the cursor item's grid: a pointer in the .bss (0 at start). Picking up from a grid (0x5c52e2, with that
// grid) and from the equipment, and MoveHero (0x5c2d37 and 0x59bf32, with 0x78a9bb0) write it. MuRet picks up from the
// inventory, the trade and personal shop grids (CL9 milestone 7, 0x5c4110) and the NPC shop, warehouse, chaos box and
// trainer grids (CL9 milestone 6). 0x5be150 returns the item to the own trade grid and to the shop's (0x5be191 and
// 0x5be3eb); the other's (0x78a5a20) has no branch and goes on like the inventory's.
enum class CursorGrid : std::uint8_t
{
    None,         // 0
    Inventory,    // 0x78a9bb0
    OwnTrade,     // 0x78a92a8
    OtherTrade,   // 0x78a5a20
    PersonalShop, // 0x78ab0b8
    NpcGrid,      // 0x78a7070
    ChaosBox,     // 0x7d2d380
    TrainerBox,   // 0x723c80
};

// The item on the cursor and where it came from, four globals of the .bss that start at 0.
struct CursorItem
{
    // 0x7879f80: the item, a 0x48-byte ItemState. 0x5f7b10 draws it (CL8 milestone 4).
    ItemState item{};
    // 0x7879fbc, the item's +0x3c (occupied): above 0 with an item on the cursor. MuRet keeps it apart, and whoever
    // picks up or drops the item writes both.
    std::int32_t count = 0;
    // 0x78ab9b8: the grid it came from (CL8 milestone 4).
    CursorGrid grid = CursorGrid::None;
    // [0x78a6758]: 0 at start. 0x5bc740, after putting an item in one of the inventory grids, compares it signed with
    // 12 (0x5bcd0b and 0x5bd08b) and, if lower, opens the own record for the speeds (0x54fe10). Fifteen places of the
    // inventory and game interface write it (0x44add8, 0x561b6d, 0x561bf7, 0x59bf3c, 0x5c2d5c, 0x5c5131, 0x5c5154,
    // 0x5c51c3, 0x5c51f8, 0x5c5277, 0x5c5301, 0x5c5330, 0x5c6c15, 0x5c8edd and 0x5c8f53; *static*). MuRet has the
    // inventory's: picking up from the grid (0x5c5301) and from the equipment (0x5c2d5c) and MoveHero (0x59bf3c), the
    // place the item came from.
    std::int32_t slot78a6758 = 0;
};
} // namespace Client::Kernel
