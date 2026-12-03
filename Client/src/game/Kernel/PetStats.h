#pragma once

#include <cstddef>
#include <cstdint>

namespace Client::Kernel
{
// The pets of 0x723960 (CL9 milestone 4): 0x14 bytes per type, three (0x420cd0 zeroes fifteen dwords).
inline constexpr std::size_t PetStatsCount = 3;
inline constexpr std::size_t RavenPetStats = 0;
inline constexpr std::size_t DarkHorsePetStats = 1;

struct PetStats
{
    std::uint32_t experience = 0;     // +0: the A9's DWORD (pkt[8])
    std::uint32_t nextExperience = 0; // +4: (level + 11) · (level + 1)³ · 100, in 32 bits (0x4221d0)
    std::uint16_t level = 0;          // +8: pkt[6]
    std::uint16_t durability = 0;     // +0xa: the durability of the own record's horse (+0xdc6) or of the label
    // +0xc to +0x12: what 0x4221d0 computes from the level, the leadership (+0x36 + +0x20 of the own record) and, for
    // the horse, the strength and +0x2a. The pet window (0x4249a0) and its tooltip (0x422990) read them.
    std::uint16_t word0c = 0;
    std::uint16_t word0e = 0;
    std::uint16_t word10 = 0;
    std::uint16_t word12 = 0;
};

// 0x723914, 0x723918 and 0x72391c: the last item the pets' tooltip (0x422990) asked the A9 for. If the item it shows
// is not that one (another place in the box, another type or another D+4), it notes it, asks for the A9 and draws
// nothing that frame. They start at 0 (the .bss). 0x421d90, from the trade (0x44b910, CL9.3), zeroes eighteen dwords
// from 0x723918: the type and D+4, not the key.
struct PetTooltipQuery
{
    // ((y & 0xffff) << 16) | (x & 0xffff), with 0x422990's x and y: the box's top center.
    std::uint32_t key = 0;
    std::uint16_t type = 0;
    // The item's D+4 (Kernel::ItemState::scalar1Low).
    std::uint32_t scalar = 0;
};
} // namespace Client::Kernel
