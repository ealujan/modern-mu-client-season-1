#pragma once

#include "Core/Expected.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Actors/ActorWalk.h"
#include "Actors/ActorCooldownServices.h"
#include "GameApi.h"
#include "Kernel/StepTime.h"
#include "Maps/MapId.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <string>

namespace Client::Crt
{
class CrtRandom;
}
namespace Client::Kernel
{
struct ActorState;
} // namespace Client::Kernel

namespace Client::Actors
{
struct MovementSpeedSharedState;

struct ActorMotionContext
{
    // Fenrir's speed (0x7d3a0d0 and 0x7d3a0d4).
    MovementSpeedSharedState& movementSpeed;
    // The current world (DAT_006c9dd0).
    Maps::MapId map;
    Crt::CrtRandom& random;
    std::function<double(float, float)> height;
    // 0x4eac0a..0x4eac41: the A* flag 0x4eac00 computes on entry (Actors::CrywolfAltarGoal) for the path
    // retry (0x508e0e). Nothing in 0x508ba0 before the retry changes what it looks at.
    bool altarGoal = false;
    // The step's time base (ADR 0030).
    const Kernel::StepTime& time = Kernel::OriginalStepTime();
};
// MovePath's logical accesses are kept before and after each store, without touching the target.
[[nodiscard]] GAME_API bool MoveActorPath(Kernel::ActorState& actor, std::uint8_t rotate, Crt::CrtRandom& random,
                                          const Kernel::StepTime& time = Kernel::OriginalStepTime(),
                                          double stride = std::numeric_limits<double>::infinity());
// `snapped`, the way MovePath's arrival put the actor on its last cell in this step, which 60 takes off the step.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
UpdateActorPosition(Kernel::ActorState& actor, const ActorMotionContext& context, float snapped = 0.0f);
// 0x508ba0. The caller leaves the hero out. Standing still it retries without moving; walking it advances even
// after the arrival snap and after fixing the yaw of D3. It uses the live TerrainWall, without rebuilding it.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
StepOtherActorMotion(Kernel::ActorState& actor, const ActorWalkContext& walk, const ActorMotionContext& motion,
                     Data::Terrain::TerrainLayer<std::uint16_t>& walls);
// Only 0x505de0 calls it, for seen characters. The subtraction happens before its effects.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
StepActorCooldown(Kernel::ActorState& actor, Crt::CrtRandom& random, const ActorCooldownServices& services = {});
} // namespace Client::Actors
