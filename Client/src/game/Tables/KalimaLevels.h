#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The levels that enter each Kalima, which the Lost Map's tooltip (0x437c90), its drop (0x4379f0) and the Kalima
// sounds (0x4379a0) read.
namespace Client::Tables
{
// The seven Kalimas, one row each.
inline constexpr std::size_t KalimaCount = 7;

struct KalimaLevelRange
{
    std::int32_t minimum = 0;
    std::int32_t maximum = 0;
};

// 0x6b8b18..0x6b8b87 (.rdata), signed dwords: seven rows for the classes other than 3 and 4, then seven for 3 and 4
// (+0x1d4 & 7), which start KalimaCount rows in. Every maximum is 999, even where the ranges overlap.
inline constexpr std::array<KalimaLevelRange, 2 * KalimaCount> KalimaLevels{{{40, 999},
                                                                             {131, 999},
                                                                             {181, 999},
                                                                             {231, 999},
                                                                             {281, 999},
                                                                             {331, 999},
                                                                             {350, 999},
                                                                             {20, 999},
                                                                             {111, 999},
                                                                             {161, 999},
                                                                             {211, 999},
                                                                             {261, 999},
                                                                             {311, 999},
                                                                             {350, 999}}};
} // namespace Client::Tables
