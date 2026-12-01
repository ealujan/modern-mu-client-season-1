#pragma once

#include "Kernel/PartySlot.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// The party and the confirmation box (CL9 milestone 7, 04 § La party), in the .bss. The packets write them
// (Social/SocialEvents) and their windows read them.
namespace Client::Social
{
struct PartyState
{
    std::array<Kernel::PartySlot, Kernel::PartySlots> slots{};
    // 0x78aba4c: the inviter's key (40), which dialog 0x77 returns in the 41. The one followed (0x6c8e50) is
    // GameMovementState::followTarget.
    std::int32_t requestKey = 0;
};

// 0x575d9d0 (0x471e80, 0x471650's object): dialog 0x9c's confirmation box. 0x4716e0 opens it (only from 0x5ea290,
// with the 1000 and text 1131) and 0x471930 handles it: +0 the id that 0x623750 receives, +4 the button count (1 or 2)
// and +8 the lines (a std::vector of std::string).
struct ConfirmBoxState
{
    std::int32_t id = 0;
    std::int32_t type = 0;
    std::vector<std::string> lines;
};

// The trade, the duel and the personal shops, which other modules read, are Kernel::TradeState, Kernel::DuelState and
// Kernel::PersonalShopState; the dialog field's length and the typed zen are Ui::ChatInputState's.
struct SocialState
{
    PartyState party{};
    ConfirmBoxState confirmBox{};
};
} // namespace Client::Social
