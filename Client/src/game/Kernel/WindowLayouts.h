#pragma once

#include "Kernel/OwnCharacterRecord.h"

#include <array>
#include <cstdint>

// Where the windows put their places, in reference units from the window's corner (interface step 6). The game keeps
// the corner (HudState::inventoryX and inventoryY, which the event chips and window 0x2000 share) and a skin's
// document writes the places; the steps, the 3D items, the numbers and Items add them to whatever corner the frame
// holds, as the original adds its constants.
namespace Client::Kernel
{
// A place of a window, in reference units from its corner.
struct LayoutBox
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;

    friend bool operator==(const LayoutBox&, const LayoutBox&) = default;
};

// The inventory's places from its corner (HudState::inventoryX, inventoryY), the original's by default. Stage 18 writes
// them; the steps, the 3D items, the numbers and Items read them a frame later, as they read the corner.
struct InventoryLayout
{
    // NoteTheMouseOverTheWindows (0xbe by 0x1b1).
    std::int32_t width = 190;
    std::int32_t height = 433;
    // 8 × 8 cells of 20; StepTheInventoryWindow splits the equipment from the grid at its top.
    LayoutBox grid{15, 200, 160, 160};
    // By slot: the left and right hands, helm, armor, pants, gloves, boots, wings, pet, pendant and the two rings.
    std::array<LayoutBox, OwnEquipmentSlotCount> equipment{{{15, 89, 40, 60},
                                                            {134, 89, 40, 60},
                                                            {75, 46, 40, 40},
                                                            {75, 89, 40, 60},
                                                            {75, 152, 40, 40},
                                                            {15, 152, 40, 40},
                                                            {134, 152, 40, 40},
                                                            {115, 46, 60, 40},
                                                            {15, 46, 40, 40},
                                                            {55, 89, 20, 20},
                                                            {55, 152, 20, 20},
                                                            {115, 152, 20, 20}}};
    LayoutBox close{20, 395, 24, 24};
    LayoutBox repair{48, 395, 24, 24};
    LayoutBox shop{76, 395, 24, 24};
    LayoutBox setLabel{14, 22, 162, 20};

    friend bool operator==(const InventoryLayout&, const InventoryLayout&) = default;
};
} // namespace Client::Kernel
