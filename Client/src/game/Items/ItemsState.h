#pragma once

#include "Kernel/ItemState.h"
#include "Tables/ItemCode.h"

#include <cstdint>

// What the inventory owns of the original's globals outside its grids.
namespace Client::Items
{
// 0x20: the 0x220-byte entry of `key & 0x7fff` (0 past 999) at 0x77f46c8.
inline constexpr std::uint16_t FloorItemIndexMask = 0x7fff;
inline constexpr std::int32_t FloorItemCount = 1000;
// 0x608369.
inline constexpr Tables::ItemCode ZenItem = Tables::ItemCodes::Zen;

// The floor items' globals (CL9 milestone 5; 06 § Los ítems del piso).
struct FloorItemGlobals
{
    // 0x77f27b0 (.bss 0): the floor item about to be picked up. The bar (0x5ac9a1) and MoveHero (0x59dc8e) write it;
    // 0x5650c0 (its case 1) and the 22's notice (0x4d0f5f) read it.
    std::int32_t chosen = 0;
    // 0x77f3b40 (.bss 0): at 1 only while the bar calls 0x5650c0 (0x5ac9a7..0x5ac9bc), which then skips the distance
    // to the target.
    std::uint8_t fromSpace = 0;
    // 0x6c82e8 (.data −1): the item asked for with the C1 22. While it is not −1, 0x5650c0 asks for no other; the 22
    // (0x4d10b9) and 0x4c2480 (0x4c24cf) set it back to −1.
    std::int32_t pendingPickUp = -1;
    // 0x6c82ec (.data −1): the place of the item dropped with the C1 23 (0x5e068d). The 23 sets it back to −1
    // (0x4d13d1, 0x4d13e5) and nobody reads it.
    std::int32_t pendingDrop = -1;
};

// The dword +4 of the dialogs' item (0x78a59cc) at 0xff: no item (0x630db4..0x630deb, 0x628582..0x62858e).
inline constexpr std::uint32_t NoDialogItem = 0xff;

struct ItemsState
{
    FloorItemGlobals floor{};
    // 0x78a59c8: the dialogs' item (0x633110 draws it, 0x63330f names it, 0x623e70 uses it), with the grid cell in
    // byte +9 (0x78a59d1), padding in the ItemState. The fruit writes it (0x5c8083, CL9 milestone 5).
    Kernel::ItemState dialogItem{};
    std::uint8_t dialogItemCell = 0;
    // 0x77f3cc8: the place the outgoing C1 .. 24 goes to (0x5ca4b0, 0x5bf209, 0x59bf46).
    std::int32_t moveTarget = 0;
    // 0x787a518: the copy of the item under the mouse that the label reads (0x5c42a7 and 0x5c3aba). Picking up an
    // item sets its type to 0xffff (0x5c5358, 0x5c2d74).
    Kernel::ItemState hoveredCopy{};
    // [0x78abb10]: 1 with the inventory's repair button (Items::RepairPriceOf).
    std::int32_t field78abb10 = 0;
};
} // namespace Client::Items
