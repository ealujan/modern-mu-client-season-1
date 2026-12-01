#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The duel (CL9 milestone 7, 04 § El duelo): the AA..AD packets write it (Social/SocialEvents) and the duel's windows,
// the characters' cloth and the attack cursor read it.
namespace Client::Kernel
{
// 0x78abae0..0x78abaea: the name and its terminator.
inline constexpr std::size_t DuelNameSize = 11;

// 0x78abad8, 0x78abadc and 0x78abae0 are also read by the attack cursor (0x558bb0, Hero/HeroAttack): this is the only
// copy (08 P-C206 b).
struct DuelState
{
    // 0x78abad8: the duel in progress (0x5a6cc0's scoreboard).
    std::uint8_t active = 0;
    // 0x78abadc.
    std::int32_t rivalKey = 0;
    std::array<std::byte, DuelNameSize> rivalName{};
    // 0x78abaf8 and 0x78abafc (AD).
    std::int32_t ownScore = 0;
    std::int32_t rivalScore = 0;
    // 0x5767814 and 0x5767816, which the AB checks and clears (0x4e4d58), are the F3 22's time (EventGlobals::timeKind
    // and timeValue, 08 P-C201).
};
} // namespace Client::Kernel
