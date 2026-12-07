#pragma once

#include "Tables/ItemCode.h"

#include <array>
#include <cstdint>

namespace Client::Kernel
{
// 0x6c8e40, 0x6c8e44 and 0x6c8e48 (.data 0x1c00, 0x1c04 and 0x1c08: the small life potion, the small mana potion and
// the antidote) and their levels in 0x77f3b34, 0x77f3b38 and 0x77f3b3c (.bss 0). The F3 30 changes them (0x4dd570,
// milestone 3), and the HUD's items read them (Items/HudItems.h).
struct QuickSlots
{
    std::array<std::int32_t, 3> types{Number(Tables::ItemCodes::Apple), Number(Tables::ItemCodes::SmallManaPotion),
                                      Number(Tables::ItemCodes::Antidote)};
    std::array<std::int32_t, 3> levels{};
};
} // namespace Client::Kernel
