#include "Actors/In/MovementReplies.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ModelEffectArguments.h"
#include "Kernel/PlayerKey.h"
#include "Tables/PlayerModels.h"
#include "Protocol/Movement/Movement.h"
#include "Models/LogicalAccess.h"
#include "Math/OriginalAngles.h"
#include "Models/Skeleton.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorShock.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorWalk.h"
#include "Actors/WalkPath.h"
#include "Actors/In/ActionReply.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldEntryResources.h"
#include "Terrain/WorldTerrain.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Assets/FaunaModels.h"
#include "Terrain/TerrainDefines.h"
#include "Models/Cloth.h"

#include <glm/ext/vector_float3.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace Client::Actors::In
{
namespace
{
constexpr std::size_t SearchActorCount = 400;
constexpr std::uint16_t JumpingActor = 0x186;
constexpr std::uint16_t NoRandomShock = 0x113;
using Terrain::CellSize;
constexpr float NormalDamageScale = 15.0f;
constexpr float HighlightDamageScale = 50.0f;
constexpr float DuplicateHeight = 10.0f;
constexpr float DuplicateScale = 5.0f;
constexpr float FirstDuplicateLight = 0.4f;
constexpr float SecondDuplicateLight = 0.2f;
Kernel::ActorState* FindActor(Kernel::WorldState& world, std::uint16_t key)
{
    for (std::size_t slot = 0; slot < SearchActorCount; ++slot)
    {
        Kernel::ActorState& actor = world.Actors()[slot];
        if (actor.alive && actor.key == key)
            return &actor;
    }
    return nullptr;
}
void WriteCell(std::uint8_t value, std::uint8_t& cell, std::uint8_t& depth, Crt::CrtRandom& random)
{
    const Models::LogicalAccess access(depth, random, Models::SmallLogicalCloseRandoms);
    cell = value;
} // namespace Client::Actors::In
Core::Expected<ActorStopContext, std::string> StopContext(const Kernel::ActorState& actor,
                                                          const Kernel::WorldEntryResources& resources)
{
    const auto* skeleton = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
    if (skeleton == nullptr && actor.type == Tables::PlayerSkeletonModel)
        return Core::Unexpected(std::string("0x4c6790: falta Player.bmd para la acción del personaje"));
    static const Models::Skeleton EmptySkeleton;
    const Models::Skeleton* playerSkeleton = skeleton != nullptr ? skeleton : &EmptySkeleton;
    const Models::Skeleton* actorSkeleton =
        actor.type == Tables::PlayerSkeletonModel ? nullptr : MonsterSkeletonOf(resources, actor.type);
    return ActorStopContext{
        .runtime = resources.world.Runtime(),
        .scene = Kernel::SceneId::Game,
        .playerSkeleton = *playerSkeleton,
        .items = resources.items,
        .random = resources.cloth.random,
        .terrainWalls =
            Kernel::TerrainOf(resources).attributes ? &Kernel::TerrainOf(resources).attributes->cells : nullptr,
        .actorSkeleton = actorSkeleton,
        .modelSounds = Assets::FaunaModelsOrEmpty(Kernel::FaunaModelsOf(resources)).SoundActions(actor.type)};
}
Core::Expected<void, std::string> ApplyOtherWalk(Kernel::ActorState& actor,
                                                 const Kernel::WorldEntryResources& resources)
{
    if (actor.movementCooldown != 0)
        return {};
    auto& random = resources.cloth.random;
    {
        const Models::LogicalAccess y(actor.cellYAccesses, random, Models::SmallLogicalCloseRandoms);
    }
    {
        const Models::LogicalAccess x(actor.cellXAccesses, random, Models::SmallLogicalCloseRandoms);
    }
    const auto& attributes = Kernel::TerrainOf(resources).attributes;
    if (!attributes)
        return Core::Unexpected(std::string("0x4eac00: faltan las paredes vigentes para el D3 recibido"));
    // 0x4eac0a..0x4eac41: with a Crywolf altar in 0x6c8e54, the A* flag also in another's D3.
    const auto path =
        FindThePath(resources.world, attributes->cells, {actor.cellX, actor.cellY}, {actor.targetX, actor.targetY});
    actor.movement = path.has_value() ? 1 : 0;
    if (path)
    {
        actor.path = *path;
        return {};
    }
    const auto context = StopContext(actor, resources);
    if (!context.HasValue())
        return Core::Unexpected(context.Error());
    const auto stopped = SetActorStop(actor, context.Value());
    if (!stopped.HasValue())
        return Core::Unexpected(stopped.Error());
    return {};
}
Core::Expected<void, std::string> ApplyJumpingWalk(Kernel::ActorState& actor,
                                                   const Kernel::WorldEntryResources& resources)
{
    auto& random = resources.cloth.random;
    {
        const Models::LogicalAccess x(actor.cellXAccesses, random, Models::SmallLogicalCloseRandoms);
        const Models::LogicalAccess y(actor.cellYAccesses, random, Models::SmallLogicalCloseRandoms);
        actor.cellX = actor.targetX;
        actor.cellY = actor.targetY;
        actor.angles.z = static_cast<float>(Math::CreateAngle(actor.position.x, actor.position.y,
                                                              static_cast<float>(actor.cellX) * CellSize,
                                                              static_cast<float>(actor.cellY) * CellSize));
    }
    const auto context = StopContext(actor, resources);
    if (!context.HasValue())
        return Core::Unexpected(context.Error());
    // 0x4f37c0 → 0x4ea030 with the character's model: 0x186 is a monster (GS 0.97 sends its D3 from
    // gObjMonster, which calls CGMoveRecv), with its model in Assets::AssetsState::fauna (MonsterSkeletonOf).
    const auto walked = SetActorWalk(actor, {context.Value(), resources.world.ActionSpeeds(), false,
                                             context.Value().actorSkeleton, context.Value().modelSounds});
    if (!walked.HasValue())
        return Core::Unexpected(walked.Error());
    actor.byte399 = 1;
    return {};
}
void CreateRisingDamage(const DamageReplyCreators& creators, Kernel::WorldState& world, const glm::vec3& position,
                        std::int32_t amount, const glm::vec3& light, float scale)
{
    creators.number(world, position, amount, light, scale, true);
}
void SubtractHeroLife(std::uint16_t amount, const Kernel::WorldEntryResources& resources)
{
    const Models::LogicalAccess access(resources.world.Runtime().ownRecordDepth, resources.cloth.random,
                                       Models::OwnRecordCloseRandoms);
    auto& life = resources.world.OwnCharacter().life;
    life = amount >= life ? 0 : static_cast<std::uint16_t>(life - amount);
}
glm::vec3 DamageLight(std::uint8_t type, bool hero)
{
    switch (type)
    {
    case 0:
        return {1.0f, hero ? 0.0f : 0.6f, 0.0f};
    case 1:
        return {0.0f, 1.0f, 1.0f};
    case 2:
        return {0.0f, 1.0f, 0.6f};
    case 3:
        return {0.0f, 0.6f, 1.0f};
    case 4:
        return {1.0f, 0.0f, 1.0f};
    case 5:
        return {0.0f, 1.0f, 0.0f};
    default:
        return {1.0f, 1.0f, 1.0f};
    }
}
// 0x4cb30b..0x4cb3b0: the 0x20a hero with +0x78 & 0x100 (the shield of the wizard's skill, 0x4e641a) that takes a hit
// without a shake. The character of slot [0x5767964] (WorldRuntime::lastAttacker: that of the last 18 with 0x78 or
// 0x79, or the source of the last 19, 69 or 1A, with 400, the slot after the table's 400, if it was not there; 0
// before the first) is the one striking: 0x4e93f0 gives the heading from it to the hero and, if it differs from its
// own (+0x24) by less than 10 (0x6b8d30, a double; also unordered, with NaN), 0x518cf0(0x109, the hero's +0x10,
// (0, 0, heading + 180), +0xf4, 0, hero, −1, 0, 0, 0, 0): the shield, facing the striker. The original does not check
// whether that slot is alive: it reads whatever is there. No rand(); with the table full, nothing.
Core::Expected<void, std::string> RaiseTheShield(Kernel::ActorState& hero, const Kernel::WorldEntryResources& resources,
                                                 const DamageReplyCreators& creators)
{
    constexpr std::int16_t ShieldEffect = 0x109;
    constexpr double FacingSpan = 10.0; // 0x6b8d30
    constexpr double Behind = 180.0;    // 0x6b86bc
    Kernel::WorldState& world = resources.world;
    const std::int32_t source = world.Runtime().lastAttacker;
    const auto actors = world.Actors();
    if (source < 0 || static_cast<std::size_t>(source) >= actors.size())
        return Core::Unexpected(
            std::format("0x4cb347: el lugar {} de [0x5767964] cae fuera de la tabla de personajes", source));
    const Kernel::ActorState& striker = actors[static_cast<std::size_t>(source)];
    const double heading = Math::CreateAngle(striker.position.x, striker.position.y, hero.position.x, hero.position.y);
    // 0x4cb361..0x4cb376: fabs and fcomp with test ah,1: C0 also unordered.
    if (std::fabs(heading - static_cast<double>(striker.angles.z)) >= FacingSpan)
        return {};
    const Kernel::ModelEffectArguments shield{.type = ShieldEffect,
                                              .position = hero.position,
                                              .angles = {0.0f, 0.0f, static_cast<float>(heading + Behind)},
                                              .light = hero.light,
                                              .subtype = 0,
                                              .key = 0xffff};
    if (auto made = creators.shield(shield, &hero, world, resources.cloth.random); !made.HasValue())
        return Core::Unexpected(std::format("0x4cb3b0: {}", made.Error()));
    return {};
}
void CreateOrdinaryDamage(const Protocol::Movement::Damage& reply, Kernel::ActorState& actor, bool hero,
                          const Kernel::WorldEntryResources& resources, const DamageReplyCreators& creators)
{
    if (reply.amount == 0)
    {
        CreateRisingDamage(creators, resources.world, actor.position, -1, glm::vec3(hero ? 1.0f : 0.5f),
                           NormalDamageScale);
        return;
    }
    const glm::vec3 light = DamageLight(reply.type, hero);
    const float scale = (reply.flag || (reply.type >= 1 && reply.type <= 3)) ? HighlightDamageScale : NormalDamageScale;
    const int duplicates = (reply.flag || reply.doubleHit) ? 2 : 0;
    glm::vec3 position = actor.position;
    for (int index = 0; index < duplicates; ++index)
    {
        const float dim = index == 0 ? FirstDuplicateLight : SecondDuplicateLight;
        const float enlarged = index == 0 ? scale : scale + DuplicateScale;
        CreateRisingDamage(creators, resources.world, position, reply.amount, light - glm::vec3(dim), enlarged);
        position.z = static_cast<float>(static_cast<double>(position.z) + DuplicateHeight);
    }
    // 0x4cb614 jumps to 0x4cb6c1 and then falls into 0x4cb6c9: bit 7 also emits the final normal one.
    if (reply.flag)
        CreateRisingDamage(creators, resources.world, position, reply.amount, light, scale + DuplicateHeight);
    CreateRisingDamage(creators, resources.world, actor.position, reply.amount, light, scale);
}
} // namespace
Core::Expected<void, std::string> ApplyWalkReply(const Protocol::Movement::Walk& reply, Kernel::PlayerKey player,
                                                 const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState* actor = FindActor(resources.world, reply.characterId);
    if (actor == nullptr || actor->dying != 0)
        return {};
    actor->direction = reply.direction;
    if (reply.characterId == player.Value())
    {
        if (actor->movement != 0)
            return {};
        WriteCell(reply.cell.x, actor->cellX, actor->cellXAccesses, resources.cloth.random);
        WriteCell(reply.cell.y, actor->cellY, actor->cellYAccesses, resources.cloth.random);
        return {};
    }
    actor->targetX = reply.cell.x;
    actor->targetY = reply.cell.y;
    return actor->type == JumpingActor ? ApplyJumpingWalk(*actor, resources) : ApplyOtherWalk(*actor, resources);
}
Core::Expected<void, std::string> ApplyDamageReply(const Protocol::Movement::Damage& reply, Kernel::PlayerKey player,
                                                   const Kernel::WorldEntryResources& resources,
                                                   const DamageReplyCreators& creators)
{
    if (creators.number == nullptr || creators.shield == nullptr)
        return Core::Unexpected(std::string("0x4caae0: faltan los creadores de los números de daño y del escudo"));
    Kernel::ActorState* actor = FindActor(resources.world, reply.characterId);
    if (actor == nullptr)
        return {};
    const bool hero = reply.characterId == player.Value();
    if (reply.shock)
    {
        if (auto shocked = SetActorShock(*actor, reply.amount, resources); !shocked.HasValue())
            return shocked;
        CreateRisingDamage(creators, resources.world, actor->position, reply.amount, {1.0f, 0.0f, 0.0f},
                           NormalDamageScale);
        if (hero)
            SubtractHeroLife(reply.amount, resources);
    }
    else
    {
        if (hero)
        {
            SubtractHeroLife(reply.amount, resources);
            constexpr std::uint32_t DefensiveEffectFlag = 0x100;
            if ((actor->flags78 & DefensiveEffectFlag) != 0 && actor->type == Tables::PlayerSkeletonModel)
                if (auto shielded = RaiseTheShield(*actor, resources, creators); !shielded.HasValue())
                    return shielded;
        }
        else if (actor->word376 != NoRandomShock && (resources.cloth.random.Next() & 1) == 0)
        {
            if (auto shocked = SetActorShock(*actor, reply.amount, resources); !shocked.HasValue())
                return shocked;
        }
        CreateOrdinaryDamage(reply, *actor, hero, resources, creators);
    }
    actor->damage = reply.amount;
    return {};
}
} // namespace Client::Actors::In
