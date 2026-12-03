#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::Kernel
{
struct ActorState;
struct GuildDirectory;
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

// The castle's gates and owner changes: 0x44f340/0x44f560, 0x42a110 and 0x42ae60.
namespace Client::CastleSiege
{
struct CastleSiegeState;

inline constexpr std::size_t CastleBattleActorCount = 400;

// The viewport entry only changes the action and the collision; it keeps the flags and asks for no sound.
[[nodiscard]] Core::Expected<void, std::string> SetTheCastleGateState(Kernel::ActorState& actor, bool open,
                                                                      const Kernel::WorldEntryResources& resources);

// The B2 reply also changes the whole flags and asks for the sound after the collision.
[[nodiscard]] Core::Expected<void, std::string> SetTheCastleGate(Kernel::ActorState& cellsActor,
                                                                 Kernel::ActorState& gate, bool open,
                                                                 const Kernel::WorldEntryResources& resources);

// Compares the alliance name of the 400 live and visible characters, after dropping each layer.
[[nodiscard]] Core::Expected<void, std::string> ApplyTheCastleOwner(std::string_view name, Kernel::WorldState& world);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyTheCastleOwner(std::string_view name, std::span<Kernel::ActorState, CastleBattleActorCount> actors,
                    const Kernel::GuildDirectory& guild);

// 0x4ca799..0x4ca7cd: what 0x14 (0x4ca780, the one that removes characters from the viewport) does for each key with
// the object of 0x5767924, before 0x510ff0: with the whole key (without the AND 0x7fff) at 0x13d it clears +4, +5 and
// +6; with another, +0x1f, +0x20 and +0x21. Without an object, nothing.
GAME_API void ForgetTheSwitchHolder(CastleSiegeState& castle, std::uint16_t key);
} // namespace Client::CastleSiege
