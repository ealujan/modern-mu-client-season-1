#pragma once

#include <cstdint>

namespace Client::Skills
{
struct SkillsState
{
    // [0x6c88ac] (.data, 15): after how many steps of +0x381 0x4fd5f0's skill runs (0x4fdbe5, signed). Only 0x4f97b0
    // writes it: 15 at 0x4f987d, before its switch, and 5 at 0x4f9ee2, a skill case (milestone 4).
    std::int32_t threshold = 15;
};
} // namespace Client::Skills
