#include "Monsters/ModelBody.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Math/Angles.h"
#include "Models/Animation.h"
#include "Math/OriginalAngles.h"
#include "Math/Ftol.h"
#include "Models/Skeleton.h"
#include "Actors/ActorConstruction.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Assets/ModelIds.h"
#include "Assets/MonsterModelTable.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>

namespace Client::Monsters
{
namespace
{
// 0x4f96e2..0x4f9737.
constexpr std::uint16_t BlinkingModel = 0x192;
constexpr std::uint16_t SlowDyingModel = 0x1a9;
constexpr std::uint8_t DyingAction = 6;
constexpr float LateFrame = 6.0f;         // 0x6b87f4
constexpr float FasterLateFactor = 4.0f;  // 0x6b8a44
constexpr float SlowerDyingFactor = 0.5f; // 0x6b882c

// 0x4fcbb8 and 0x4fce68: the type that does not go through 0x4ea030.
constexpr std::uint16_t NamedModel = 0xc5;
// 0x4fcbef..0x4fcbfc: type 0x28 in map 1 (Dungeon).
using Assets::DungeonModel;
using Maps::DungeonMap;
// 0x4fcc11..0x4fcc1b: the monsters, from Monster01 (0x152) to before 0x1ca.
using Assets::FirstMonsterModel;
constexpr std::uint16_t EndOfMonsterModels = 0x1ca;
// 0x4fcc48..0x4fcc62: the actions that go back to 0.
constexpr std::array<std::uint8_t, 7> RestingActions{1, 5, 3, 4, 8, 9, 0xb};
// 0x4fcc7a..0x4fcc86
constexpr std::uint16_t FirstTalkingNpc = 0x1ce;
constexpr std::uint16_t LastTalkingNpc = 0x1cf;
constexpr int TalkingNpcSpan = 16;    // 0x4fcc9f
constexpr int TalkingNpcResting = 12; // 0x4fccab

// 0x42d893..0x42d8c5: map 30 and the byte table 0x42d9f8 over the jump table 0x42d9e8, with +0x376 − 221.
constexpr Maps::MapId CastleMap = Maps::CastleSiegeMap;
constexpr std::uint32_t CarriedFlag = 0x20000; // 0x42d99d

bool IsOneOf(std::span<const std::uint8_t> values, std::uint8_t value)
{
    for (const std::uint8_t candidate : values)
        if (candidate == value)
            return true;
    return false;
}

// 0x4ea030 with the character's model.
void SetModelAction(Kernel::ActorState& actor, const Models::Skeleton& skeleton, std::uint8_t action)
{
    Models::SetAction(actor.animation, skeleton, action);
}

// What 0x42d890 leaves of the action: the previous one (+0x112), the key (+0x118), the action (+0x111) and the
// frame (+0x114), without 0x4ea030.
void PutTheAction(Kernel::ActorState& actor, std::uint8_t action)
{
    actor.animation.previousAction = action;
    actor.animation.previousKey = 0;
    actor.animation.action = action;
    actor.animation.frame = 0.0f;
}

// 0x42d890(c, c): outside map 30, 0. In map 30, by +0x376.
bool FinishTheCastleObject(Kernel::ActorState& actor, const Models::Skeleton& skeleton, Kernel::WorldState& world,
                           Maps::MapId map)
{
    if (map != CastleMap)
        return false;
    switch (actor.word376)
    {
    case 221: // 0x42d981
    case 222:
        SetModelAction(actor, skeleton, 0);
        return true;
    case 277: // 0x42d995
        if ((actor.flags78 & CarriedFlag) == CarriedFlag)
        {
            actor.byte42c = 0;
            SetModelAction(actor, skeleton, 2);
        }
        else if (actor.flags78 == 0)
        {
            actor.byte42c = 1;
            SetModelAction(actor, skeleton, 0);
        }
        return true;
    case 286: // 0x42d8cc
    case 287:
    {
        constexpr std::uint8_t OpenedAction = 4;
        constexpr std::uint8_t OpeningAction = 5;
        constexpr std::uint8_t ClosingAction = 2;
        const std::uint8_t action = actor.animation.action;
        if (action == OpeningAction)
        {
            PutTheAction(actor, OpenedAction);
            constexpr std::uint8_t Opened = 2;
            constexpr std::int32_t OpenedTime = 0x12c;
            world.CastleFlags().castleByte7239d8 = Opened;
            actor.byte110 = 1;
            actor.dword100 = OpenedTime;
            return true;
        }
        if (action == OpenedAction || action == ClosingAction)
        {
            PutTheAction(actor, OpenedAction);
            return true;
        }
        if (action == 0)
        {
            PutTheAction(actor, 0);
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

} // namespace

float ModelSpeedOf(std::uint16_t type, std::uint8_t action, float frame, float speed)
{
    if (Actors::IsNewFace(type))
        return speed + speed;
    if (type == BlinkingModel && action == DyingAction && frame > LateFrame)
        return speed * FasterLateFactor;
    if (type == SlowDyingModel && action == DyingAction)
        return speed * SlowerDyingFactor;
    return speed;
}

Core::Expected<ModelActionEnd, std::string> FinishTheModelAction(Kernel::ActorState& actor,
                                                                 const Models::Skeleton& skeleton,
                                                                 Kernel::WorldState& world, Maps::MapId map,
                                                                 Crt::CrtRandom& random)
{
    const std::uint16_t type = actor.type;
    if (type == NamedModel)
    {
        actor.animation.action = 1;
        return ModelActionEnd::Done;
    }
    if (FinishTheCastleObject(actor, skeleton, world, map))
        return ModelActionEnd::AdvanceAgain;
    if (map == DungeonMap && type == DungeonModel)
    {
        SetModelAction(actor, skeleton, 0);
        return ModelActionEnd::Done;
    }
    if (type >= FirstMonsterModel && type < EndOfMonsterModels)
    {
        const std::uint8_t action = actor.animation.action;
        // 0x4fcc1d..0x4fcc3c: +0x38a at 1 (the ECX at 1 of 0x4fcbd5) before 0x52e810, which the caller runs.
        if (action == DyingAction)
        {
            if (actor.byte38a != 0)
                return ModelActionEnd::Done;
            actor.byte38a = 1;
            return ModelActionEnd::LeaveRemains;
        }
        if (IsOneOf(RestingActions, action))
            SetModelAction(actor, skeleton, 0);
        return ModelActionEnd::Done;
    }
    if (type >= FirstTalkingNpc && type <= LastTalkingNpc)
    {
        if (random.Next() % TalkingNpcSpan < TalkingNpcResting)
        {
            SetModelAction(actor, skeleton, 0);
            return ModelActionEnd::Done;
        }
        SetModelAction(actor, skeleton, static_cast<std::uint8_t>(1 + random.Next() % 2));
        return ModelActionEnd::Done;
    }
    if (Actors::IsNewFace(type))
        return ModelActionEnd::Done;
    SetModelAction(actor, skeleton, static_cast<std::uint8_t>(random.Next() % 2));
    return ModelActionEnd::Done;
}

void LookAtTheTarget(Kernel::ActorState& actor, const Kernel::ActorState& target)
{
    const auto heading =
        static_cast<float>(Math::CreateAngle(actor.position.x, actor.position.y, target.position.x, target.position.y));
    // 0x4ea11a..0x4ea128: C0 at 1 (less or unordered, NaN) looks.
    constexpr double FacingLimit = 90.0; // 0x6b8948
    const double distance = Math::AngleDistance(actor.angles.z, heading, 1);
    if (!(distance < FacingLimit) && !std::isnan(distance))
    {
        actor.headTurn.target = {};
        return;
    }
    constexpr double HeadHeight = 50.0;               // 0x6b86b0
    constexpr auto Share = static_cast<double>(0.2f); // 0x6b8854
    constexpr float FullTurn = Math::FullTurnAsFloat; // 0x6b869c
    actor.headTurn.target.x = static_cast<float>(static_cast<double>(actor.angles.z) - static_cast<double>(heading));
    actor.headTurn.target.y = static_cast<float>(
        (static_cast<double>(target.position.z) - (static_cast<double>(actor.position.z) + HeadHeight)) * Share);
    for (int axis = 0; axis < 2; ++axis)
        if (actor.headTurn.target[axis] < 0.0f)
            actor.headTurn.target[axis] += FullTurn;
}

Core::Expected<void, std::string> SetTheModelHeadTarget(Kernel::ActorState& actor,
                                                        std::span<const Kernel::ActorState> pool,
                                                        Crt::CrtRandom& random, const Kernel::StepTime& time)
{
    const std::uint8_t action = actor.animation.action;
    if (action == DyingAction)
        return {};
    if (action == 0)
    {
        constexpr int OneIn = 32;
        if (!time.Chance(OneIn, random)) // 0x4ea1ab
            return {};
        constexpr int TurnSpan = 128;
        constexpr int TurnCentre = 64;
        constexpr int NodSpan = 48;
        constexpr int NodCentre = 16;
        constexpr float FullTurn = Math::FullTurnAsFloat;
        actor.headTurn.target.x = static_cast<float>((random.Next() % TurnSpan) - TurnCentre);
        actor.headTurn.target.y = static_cast<float>((random.Next() % NodSpan) - NodCentre);
        for (int axis = 0; axis < 2; ++axis)
            if (actor.headTurn.target[axis] < 0.0f)
                actor.headTurn.target[axis] += FullTurn;
        return {};
    }
    constexpr std::uint8_t TrackingAction = 2;
    constexpr std::uint16_t NoTarget = 0xffff;
    if (action == TrackingAction && actor.attackTarget != NoTarget)
    {
        // 0x4ea236: MOVSX, the signed slot over 0x743a16c.
        const auto target = static_cast<std::int16_t>(actor.attackTarget);
        if (target < 0 || static_cast<std::size_t>(target) >= pool.size())
            return Core::Unexpected(
                std::format("0x4ea24c: el blanco +0x3a4 ({}) cae fuera de los {} personajes", target, pool.size()));
        LookAtTheTarget(actor, pool[static_cast<std::size_t>(target)]);
        return {};
    }
    actor.headTurn.target = {};
    return {};
}

std::optional<std::int16_t> PoseKeyOf(const Models::Skeleton& skeleton, const Models::AnimationState& animation)
{
    const auto truncated = Math::OriginalFtolLow(static_cast<double>(animation.frame));
    if (skeleton.actions.empty() || !truncated)
        return std::nullopt;
    auto key = static_cast<std::int16_t>(*truncated);
    if (key < 0)
        key = 0;
    const std::size_t action = animation.action < skeleton.actions.size() ? animation.action : 0;
    if (key >= skeleton.actions[action].keyCount)
        key = 0;
    return key;
}
} // namespace Client::Monsters
