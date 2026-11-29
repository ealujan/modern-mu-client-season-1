#pragma once

#include <array>
#include <cstdint>

// What F3 22, F3 23 and F3 24 leave of the guild battle and the Battle Soccer, which the characters, the guild, the
// duel and the HUD read.
namespace Client::Kernel
{
// 0x57678d0..0x57678e2 and 0x57678b4, 0x57678b8, 0x576796f (.bss 0): what F3 23 (0x4d9f00) leaves, the Battle Soccer
// scoreboard read by 0x5a7640 (the guild war, milestone 8) and 0x50ba30.
struct SoccerScoreGlobals
{
    // 0x57678d0: the packet's 8 bytes and a '\0' in the ninth (0x4d9f34).
    std::array<char, 9> firstName{};
    // 0x57678d9: same (0x4d9f7e).
    std::array<char, 9> secondName{};
    // 0x57678b4 and 0x57678b8, from pkt[0xc] and pkt[0x15].
    // The scoreboards 0x57678b4/8 are Kernel::BattleScores, shared with the war.
    // 0x576796f: pkt[0xc] other than 0xff.
    bool active = false;
};

// 0x57678ec..0x5767905: the F3 24 result (0x4deef0), shown by 0x5a800e and cleared by 0xa7.
struct GuildWarOutcomeState
{
    std::uint8_t present = 0;
    std::array<char, 10> firstName{};
    std::array<char, 10> secondName{};
    std::uint16_t firstScore = 0;
    std::uint16_t secondScore = 0;
};

struct GuildBattle
{
    // 0x5767814 and 0x5767816 (.bss 0): F3 22 (0x4e31f8), read by 0x5a7eb0.
    std::uint8_t timeKind = 0;
    std::uint16_t timeValue = 0;
    SoccerScoreGlobals soccer{};
    GuildWarOutcomeState guildWarOutcome{};
};
} // namespace Client::Kernel
