#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <cstdint>
#include <string>

namespace Client::Kernel
{
struct ActorState;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Actors
{
// 0x4e9cd0: Fenrir's hit action by both hands, without sound or RNG.
[[nodiscard]] std::uint8_t FenrirHitActionOf(const Kernel::ActorState& actor);
[[nodiscard]] GAME_API Core::Expected<void, std::string> SetActorShock(Kernel::ActorState& actor, std::uint16_t damage,
                                                                       const Kernel::WorldEntryResources& resources);
} // namespace Client::Actors
