#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// A place of the party (CL9 milestone 7, 04 § La party): the C1 42 writes it (Social/SocialEvents) and the party
// window, the characters' beams and the party's actors read it.
namespace Client::Kernel
{
// 0x77f3cd0: 0x24 bytes each. The 42 and the 44 do not cap them (Q-C960).
inline constexpr std::size_t PartySlots = 5;
// +0..+0xa: the name and its terminator.
inline constexpr std::size_t PartyNameSize = 11;

// A slot of 0x77f3cd0 (0x4d67e0): the name at +0 with its terminator at +0xa, the number (+0xb), the map (+0xc), the
// cell (+0xd and +0xe), the life (+0x10), the maximum (+0x14) and the 44's tenths (+0x18).
struct PartySlot
{
    std::array<std::byte, PartyNameSize> name{};
    std::uint8_t number = 0;
    std::uint8_t map = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    std::uint32_t life = 0;
    std::uint32_t maxLife = 0;
    std::uint8_t tenths = 0;
    // +0x1c: the viewport character with that name, or −1 (absent), −2 (not searched: 0x5e4140 leaves it) or −3 (the
    // published hero is not visible). 0x59e3b0 and 0x59e700 write it every frame (PartyActors.h); the .bss starts at 0
    // and the 42 does not touch it.
    std::int32_t actorIndex = 0;
    // +0x20: that character's +0x78 when it was found, or 0. With 8, the right-hand list tints it green (0x5f14c1).
    std::uint32_t actorFlags = 0;
};
} // namespace Client::Kernel
