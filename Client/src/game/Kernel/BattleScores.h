#pragma once

#include <cstdint>

namespace Client::Kernel
{
// 0x57678b4 and 0x57678b8: the scores of the guild battle, which the 64 and the soccer's F3 23 write and the guild's
// drawing reads.
struct BattleScores
{
    std::int32_t ours = 0;
    std::int32_t theirs = 0;
};
} // namespace Client::Kernel
