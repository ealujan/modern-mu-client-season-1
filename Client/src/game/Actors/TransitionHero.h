#pragma once

#include "Actors/ActorActions.h"
#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

namespace Client::Kernel
{
struct ActorState;
struct WorldEntryResources;
} // namespace Client::Kernel

// What the world's transitions and the replies do to a character with the resources: the published hero
// (0x743a170), the context of its stop (0x4f2250) and its dressing (0x512a30).
namespace Client::Actors
{
[[nodiscard]] GAME_API Kernel::ActorState& PublishedHero(const Kernel::WorldEntryResources& resources);
[[nodiscard]] GAME_API Core::Expected<ActorStopContext, std::string>
TransitionStopContext(const Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DressTransitionHero(Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources);
} // namespace Client::Actors
