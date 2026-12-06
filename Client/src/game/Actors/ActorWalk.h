#pragma once

#include "Core/Expected.h"
#include "Actors/ActorActions.h"
#include "GameApi.h"
#include "Kernel/StepTime.h"
#include "Maps/MapId.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace Client::Kernel
{
struct ActorState;
} // namespace Client::Kernel

namespace Client::Actors
{
class PlayerActionSpeeds;
struct ActorWalkContext
{
    ActorStopContext stop;
    PlayerActionSpeeds& actionSpeeds;
    bool hero = false;
    const Models::Skeleton* actorSkeleton = nullptr;
    // +0xaa of the character's model (0x612c80, Assets::FaunaModels::SoundActions), the sounds of its actions that
    // 0x4f3f0f reads with a model other than 0x20a. Empty, those of the world's ModelSounds() (MonsterSounds.h).
    std::span<const std::int16_t> modelSounds{};
    // The step's time base (ADR 0030); a packet's walk is one original step.
    const Kernel::StepTime& time = Kernel::OriginalStepTime();
};
using ActorWalkResult = ActorStopResult;
// 0x4f37c0: Run, shared speeds, action and sound suffix, in that order.
[[nodiscard]] GAME_API Core::Expected<ActorWalkResult, std::string> SetActorWalk(Kernel::ActorState& actor,
                                                                                 const ActorWalkContext& context);
// 0x508668/0x505770: per-frame latches and sound requests. The caller selects the hero.
[[nodiscard]] GAME_API std::array<std::optional<std::int32_t>, 2>
TakeActorFootstepSounds(Kernel::ActorState& actor, Maps::MapId map, std::int32_t heroCellLayer);
} // namespace Client::Actors
