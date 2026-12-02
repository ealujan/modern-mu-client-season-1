#pragma once

#include <cstdint>

namespace Client::MapScripts::Crywolf
{
// What only Crywolf's object step (0x430510) keeps between frames, in the .bss. No block copy crosses
// 0x723c04..0x723c13: each access is to its own address.
struct CrywolfObjectState
{
    // 0x723c0c: the objects' frames since the last weather draw (0x430523).
    std::int32_t frameCount = 0;
    // 0x723c10: the spin of 0x29's second sprite 0x60f, 0 to 359 (0x4305db).
    float glowRotation = 0.0f;
};
} // namespace Client::MapScripts::Crywolf
