#pragma once

#include "Kernel/PartySlot.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Kernel
{
class WorldState;
struct ActorState;
struct WorldRuntime;
} // namespace Client::Kernel

// The party's slots (CL9 milestone 7, 04 § La party), in the .bss: the packets write them (Social/SocialEvents), the
// frame's picking matches them with the characters in view (Actors/CharacterPicking, Party/PartyActors) and the
// characters' drawing reads them.
namespace Client::Kernel
{
// A slot's +0x1c: −1 not in the viewport, −2 not searched and −3 the published hero.
inline constexpr std::int32_t PartyMemberNotInView = -1;
inline constexpr std::int32_t PartyMemberNotSearched = -2;
inline constexpr std::int32_t PartyMemberIsTheHero = -3;

struct PartyState
{
    std::array<PartySlot, PartySlots> slots{};
    // 0x78aba4c: the inviter's key (40), which dialog 0x77 returns in the 41. The one followed (0x6c8e50) is
    // GameMovementState::followTarget.
    std::int32_t requestKey = 0;
};

// 0x78aba48. More than five never arrives: the 42 that brings them is discarded (0x4d67e0, Q-C960); negative, the
// loops do not run.
[[nodiscard]] std::size_t PartyMemberCount(const WorldRuntime& runtime);

// The slots of 0x77f3cd0 up to the count (0x78aba48, signed: none with 0 or less).
[[nodiscard]] std::span<const PartySlot> PartyMembers(const WorldRuntime& runtime);

// 0x59e680 over the slots PartyMembers gives (the effects' drawing, 0x50f9ee): whether some slot gives 0 in
// strncmp(slot, +0x1d9, n), with n the name's length or 1 if empty: the slot starts with the name (with the empty name,
// the empty slot). No rand().
[[nodiscard]] bool IsInTheParty(std::span<const PartySlot> members, const ActorState& actor);

// 0x59e890..0x59e948 (in 0x59e700) and 0x59e439..0x59e4ed (in 0x59e3b0), with character `index`, which the caller
// already chose: the first party slot (up to 0x78aba48) with +0x1c at −2 whose name is its own (strncmp with the
// longer of the two lengths, at least 1: the texts' equality) takes `index` and its +0x78; each slot at −2 it compares
// first sets +0x20 to 0.
void MatchThePartyMembers(WorldState& world, std::size_t index);

// 0x59ea9b..0x59eb66 (at the end of 0x59e700) and 0x59e50f..0x59e5da (of 0x59e3b0): each slot with a negative +0x1c
// sets +0x20 to 0 and +0x1c to −3 if its name is the published hero's (0x743a170) and to −1 otherwise.
void MarkTheMissingMembers(WorldState& world);
} // namespace Client::Kernel
