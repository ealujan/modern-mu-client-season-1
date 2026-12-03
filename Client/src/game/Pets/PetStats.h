#pragma once

#include "GameApi.h"
#include "Kernel/PetStats.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Client::Protocol::Pets
{
struct PetInfoReply;
}

namespace Client::Crt
{
class CrtRandom;
}

// What the pets' A9 brings: the 0x723960 table (WorldState::PetStats), the hero's raven and the own record's horse.
// Contract: Client/docs/research/06-render-escenas-y-ui.md, "El A9 de las mascotas". Each own-record access spends its
// 3848 rand() when it closes at 0.
namespace Client::Kernel
{
class WorldState;
struct DarkSpirit;
} // namespace Client::Kernel

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Pets
{
struct PetWindowState;

// 0x420cd0, from 0x657670 on the way back to the selection: 0x723910 (the tab), 0x723911 (Ui::DelegatedPanels::pet)
// and the three pets' fifteen dwords to 0. No rand().
GAME_API void ResetThePets(PetWindowState& petWindow, std::uint8_t& window,
                           std::array<Kernel::PetStats, Kernel::PetStatsCount>& pets);

// 0x4221d0(type): with the own record opened and closed, the leadership (+0x36 + +0x20) and, for the horse, strength
// (+0x18) and +0x2a; then, with type 0 or 1, that pet's next experience and +0xc..+0x12. With another type, only the
// access.
void UpdatePetStats(std::uint8_t pet, Kernel::WorldState& world, Crt::CrtRandom& random);
// The same on `pets` (WorldState::PetStats or a copy) with the given own-record access count: the pets' tooltip
// (0x422a35) calls it with the record open around it (0x5f7bc0), or with an in-between draw's copies.
void UpdatePetStats(std::uint8_t pet, const Kernel::WorldState& world,
                    std::array<Kernel::PetStats, Kernel::PetStatsCount>& pets, std::uint8_t& ownRecordDepth,
                    Crt::CrtRandom& random);

// 0x417f30(level, experience), the raven's vtable + 8: two own-record accesses (the leadership and slot 1's durability,
// +0xbce) and what comes from them in the raven (DarkSpirit::word1e2 to word45a).
void ApplyRavenInfo(Kernel::DarkSpirit& raven, std::uint8_t level, std::uint32_t experience, Kernel::WorldState& world,
                    Crt::CrtRandom& random);

// The own record's durability of equipment slot `slot`, opened and closed around the read.
[[nodiscard]] std::uint8_t OwnDurability(Kernel::WorldState& world, Crt::CrtRandom& random, std::size_t slot);
} // namespace Client::Pets
