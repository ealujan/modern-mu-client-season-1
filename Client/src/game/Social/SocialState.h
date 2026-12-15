#pragma once

#include "Social/DuelView.h"

#include <cstdint>
#include <string>
#include <vector>

// The confirmation box (CL9 milestone 7, 04 § La party), in the .bss. The packets write it (Social/SocialEvents) and
// its window reads it.
namespace Client::Social
{
// 0x575d9d0 (0x471e80, 0x471650's object): dialog 0x9c's confirmation box. 0x4716e0 opens it (only from 0x5ea290,
// with the 1000 and text 1131) and 0x471930 handles it: +0 the id that 0x623750 receives, +4 the button count (1 or 2)
// and +8 the lines (a std::vector of std::string).
struct ConfirmBoxState
{
    std::int32_t id = 0;
    std::int32_t type = 0;
    std::vector<std::string> lines;
};

// The party, the trade, the duel and the personal shops, which other modules read, are Kernel::PartyState,
// Kernel::TradeState, Kernel::DuelState and Kernel::PersonalShopState; the dialog field's length and the typed zen are
// Ui::ChatInputState's.
struct SocialState
{
    ConfirmBoxState confirmBox{};
    // The duel's documents, empty functions without the scene: they hold the request's zones and see the score and the
    // request.
    DuelPorts duelPorts{};
};
} // namespace Client::Social
