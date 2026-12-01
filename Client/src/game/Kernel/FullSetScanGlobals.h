#pragma once

#include <cstdint>

// What 0x505820 (Actors/FullSetScan.h) leaves for 0x550990 (Player/OwnDerivedStats) and the characters' drawing.
namespace Client::Kernel
{
// [0x743a178] and [0x743a17c], in the .bss: 0 at startup. Only 0x505820 writes them, both on every
// call; 0x550990 (0x550b1e..0x550b2a) and the characters' drawing (0x50ff2a..0x510313) read them.
struct Scan505820
{
    std::int32_t dword743a178 = 0;
    std::uint8_t byte743a17c = 0;
};
} // namespace Client::Kernel
