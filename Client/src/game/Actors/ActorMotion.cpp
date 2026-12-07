#include "Actors/ActorMotion.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Actors/CharacterPosition.h"
#include "Actors/MovePath.h"
#include "Actors/MovementSpeed.h"
#include "Pathfinding/PathFinder.h"
#include "Models/LogicalAccess.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorCooldownServices.h"
#include "Kernel/ActorState.h"
#include "Kernel/StepTime.h"
#include "Actors/ActorWalk.h"
#include "Maps/MapId.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/geometric.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace Client::Actors
{
namespace
{
constexpr std::uint16_t PathlessType = 0x159;
constexpr std::uint16_t SinkingDeadType = 0x154;
constexpr float DirectionDegrees = 45.0f;

std::uint8_t ReadCell(std::uint8_t& depth, std::uint8_t cell, Crt::CrtRandom& random)
{
    const Models::LogicalAccess access(depth, random, Models::SmallLogicalCloseRandoms);
    return cell;
}

void RetryPath(Kernel::ActorState& actor, Crt::CrtRandom& random, Data::Terrain::TerrainLayer<std::uint16_t>& walls,
               bool altarGoal)
{
    if (actor.movementCooldown != 0 || actor.type == PathlessType)
    {
        return;
    }
    const auto x = ReadCell(actor.cellXAccesses, actor.cellX, random);
    // 0x508c84: the first different X skips the comparing read of Y.
    if (x == actor.targetX && ReadCell(actor.cellYAccesses, actor.cellY, random) == actor.targetY)
    {
        return;
    }
    const auto startY = ReadCell(actor.cellYAccesses, actor.cellY, random);
    const auto startX = ReadCell(actor.cellXAccesses, actor.cellX, random);
    const auto path = Pathfinding::PathFinder(walls).Find({startX, startY}, {actor.targetX, actor.targetY}, altarGoal);
    if (path)
    {
        actor.path = *path;
        actor.movement = 1;
    }
}
} // namespace

bool MoveActorPath(Kernel::ActorState& actor, std::uint8_t rotate, Crt::CrtRandom& random, const Kernel::StepTime& time,
                   double stride)
{
    std::uint32_t x = actor.cellX;
    std::uint32_t y = actor.cellY;
    std::optional<Models::LogicalAccess> xAccess;
    std::optional<Models::LogicalAccess> yAccess;
    const Actors::LogicalCellEffects effects{
        .onStore = [&](Actors::LogicalAxis axis, Actors::LogicalStoreStage stage, std::uint32_t& cell)
        {
            const bool before = stage == Actors::LogicalStoreStage::BeginningBefore ||
                                stage == Actors::LogicalStoreStage::ArrivalBefore;
            auto& access = axis == Actors::LogicalAxis::X ? xAccess : yAccess;
            auto& depth = axis == Actors::LogicalAxis::X ? actor.cellXAccesses : actor.cellYAccesses;
            if (before)
            {
                access.emplace(depth, random, Models::SmallLogicalCloseRandoms);
                return;
            }
            auto& stored = axis == Actors::LogicalAxis::X ? actor.cellX : actor.cellY;
            stored = static_cast<std::uint8_t>(cell);
            access.reset();
        }};
    return Actors::MovePath({actor.path, actor.position, actor.angles.z, x, y}, rotate, effects, time, stride);
}

namespace
{
Actors::MovementSpeedInput SpeedInputOf(const Kernel::ActorState& actor, Maps::MapId map)
{
    return {.type = actor.type,
            .baseSpeed = actor.baseMovementSpeed,
            .item = actor.pet.model,
            .wings = actor.wings.model,
            .movementMode = actor.kind,
            .itemVariant = actor.pet.flags1b,
            .safeZone = actor.safeZone,
            .flags = actor.flags78,
            .map = map};
}

// What the actor walks in an original step as it sets out on this one, read on copies: the run count and the shared
// item latch keep what 0x508a80 reads after a stop.
double WalkingStride(const Kernel::ActorState& actor, const ActorMotionContext& context)
{
    std::uint8_t run = actor.run;
    Actors::MovementSpeedSharedState shared = context.movementSpeed;
    return static_cast<double>(Actors::UpdateMovementSpeed(run, shared, SpeedInputOf(actor, context.map)));
}
} // namespace

Core::Expected<void, std::string> UpdateActorPosition(Kernel::ActorState& actor, const ActorMotionContext& context,
                                                      float snapped)
{
    const auto speed = [&]()
    {
        return static_cast<double>(
            Actors::UpdateMovementSpeed(actor.run, context.movementSpeed, SpeedInputOf(actor, context.map)));
    };
    const bool updated = Actors::TryUpdateCharacterPosition({actor.position, actor.angles, actor.movementPhase,
                                                             std::cref(actor.type), std::cref(actor.pet.model),
                                                             std::cref(actor.safeZone), std::cref(context.map)},
                                                            speed, context.height, context.time, snapped);
    if (!updated)
    {
        return Core::Unexpected(std::string("0x508a80: falta la consulta de altura 0x5f93c0"));
    }
    return {};
}

Core::Expected<void, std::string> StepOtherActorMotion(Kernel::ActorState& actor, const ActorWalkContext& walk,
                                                       const ActorMotionContext& motion,
                                                       Data::Terrain::TerrainLayer<std::uint16_t>& walls)
{
    if (actor.dying != 0)
    {
        if (actor.type != SinkingDeadType)
        {
            return {};
        }
        if (!motion.height)
        {
            return Core::Unexpected(std::string("0x508e89: falta la altura del personaje 0x154 que se muere"));
        }
        actor.position.z = static_cast<float>(motion.height(actor.position.x, actor.position.y));
        return {};
    }
    if (actor.movement == 0)
    {
        RetryPath(actor, motion.random, walls, motion.altarGoal);
        return {};
    }
    const auto walked = SetActorWalk(actor, walk);
    if (!walked.HasValue())
    {
        return Core::Unexpected(walked.Error());
    }
    const glm::vec2 setOutFrom(actor.position);
    float snapped = 0.0f;
    if (MoveActorPath(actor, 1, motion.random, motion.time, WalkingStride(actor, motion)))
    {
        snapped = glm::distance(setOutFrom, glm::vec2(actor.position));
        actor.movement = 0;
        ActorStopContext stop = walk.stop;
        stop.modelSounds = walk.modelSounds;
        if (actor.type != Tables::PlayerSkeletonModel)
            stop.actorSkeleton = walk.actorSkeleton;
        const auto stopped = SetActorStop(actor, stop);
        if (!stopped.HasValue())
        {
            return Core::Unexpected(stopped.Error());
        }
        actor.angles.z = static_cast<float>(static_cast<int>(actor.direction) - 1) * DirectionDegrees;
    }
    return UpdateActorPosition(actor, motion, snapped);
}
Core::Expected<void, std::string> StepActorCooldown(Kernel::ActorState& actor, Crt::CrtRandom& random,
                                                    const ActorCooldownServices& services)
{
    if (actor.movementCooldown == 0)
    {
        return {};
    }
    --actor.movementCooldown;
    constexpr int EffectCount = 20;
    constexpr int CreatorChance = 10;
    constexpr std::int32_t FirstArrivalEffect = 0xc8;
    for (int effect = 0; effect < EffectCount; ++effect)
    {
        actor.light = glm::vec3(1.0f);
        const auto x = static_cast<float>(static_cast<double>(actor.position.x) + (random.Next() % 64 - 32));
        const auto y = static_cast<float>(static_cast<double>(actor.position.y) + (random.Next() % 64 - 32));
        const auto z = static_cast<float>(static_cast<double>(actor.position.z) + (random.Next() % 32 - 16));
        if (random.Next() % CreatorChance == 0)
        {
            if (!services.particle)
            {
                return Core::Unexpected(std::string("0x506a73: falta crear la partícula 0x5f3/1 del freno"));
            }
            const auto particle = services.particle({x, y, z}, actor);
            if (!particle.HasValue())
            {
                return Core::Unexpected(particle.Error());
            }
        }
        if (random.Next() % CreatorChance == 0)
        {
            const auto type = FirstArrivalEffect + (random.Next() & 1);
            if (!services.effect)
            {
                return Core::Unexpected(std::string("0x506ab7: falta crear el efecto 0xc8/0xc9 del freno"));
            }
            const auto arrival = services.effect(type, actor);
            if (!arrival.HasValue())
            {
                return Core::Unexpected(arrival.Error());
            }
        }
    }
    return {};
}
} // namespace Client::Actors
