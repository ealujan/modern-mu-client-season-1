#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Math/X87.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Math/OriginalRetainedMath.h"
#include "Math/OriginalRotation.h"
#include "Kernel/ActorState.h"
#include "Kernel/DrawTailState.h"
#include "Joints/JointFamilies.h"
#include "Joints/JointKernels.h"
#include "Kernel/JointRequest.h"
#include "Effects/ModelEffects.h"
#include "Tables/ItemCode.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Joints::JointFamilies
{
namespace
{
using JointKernels::AppendJointTail;
using Math::D;
using Math::F32;

// 0x530f0d..0x531214: what each creation sets.
constexpr std::int32_t RingLife = 0xf423f;                     // 0x530f15
constexpr std::int32_t BindingLife = 0x2710;                   // 0x530f4c
constexpr std::int32_t BeamLife = 0x14;                        // 0x530fa6
constexpr std::int32_t RiseLife = 0x3c;                        // 0x53107b
constexpr std::int32_t SpinLife = 0x28;                        // 0x5311a4
constexpr std::int32_t RingPoints = 0x1e;                      // 0x530f1f, 0x530f56, 0x531088, 0x5311ae
constexpr std::int32_t BeamPoints = 5;                         // 0x530fb0
constexpr std::uint16_t RingTexture = 0x62b;                   // 0x530f26, 0x530f5d
constexpr std::uint16_t BeamTexture = 0x62c;                   // 0x530fb7
constexpr std::uint16_t RiseTexture = 0x610;                   // 0x5310df
constexpr std::uint16_t SpinTexture = 0x5ac;                   // 0x531189
constexpr float RiseSpeed = std::bit_cast<float>(0x44480000u); // 0x5310f5, 800
constexpr float SpinSpeed = std::bit_cast<float>(0xc2200000u); // 0x53119a, −40
constexpr float Tenth8 = std::bit_cast<float>(0x3f4ccccdu);

// 0x535d4f..0x535db2: 10f/4 becomes /9 if +0xa0c's character rides Fenrir (0x1c37 in +0x318) outside the safe zone
// (+0x3e2), and /9 goes back to /4 otherwise. With +0xa0c at −1, nothing.
Core::Expected<void, std::string> SwapByFenrir(Kernel::JointState& joint, std::span<const Kernel::ActorState> actors)
{
    constexpr std::uint16_t FenrirModel = static_cast<std::uint16_t>(Tables::ItemModels::HornOfDoom);
    if (joint.target == -1 || (joint.subtype != 4 && joint.subtype != 9))
        return {};
    if (joint.target < 0 || static_cast<std::size_t>(joint.target) >= actors.size())
        return Core::Unexpected(std::format("0x535d63: el personaje {} (+0xa0c) del joint 0x10f/{} no está entre los "
                                            "personajes del paso",
                                            joint.target, joint.subtype));
    const auto& actor = actors[static_cast<std::size_t>(joint.target)];
    const bool riding = actor.pet.model == FenrirModel && actor.safeZone == 0;
    if (joint.subtype == 4 && riding)
        joint.subtype = 9;
    else if (joint.subtype == 9 && !riding)
        joint.subtype = 4;
    return {};
}

// 0x5360dc..0x536185: shifts the segments with the target, subtracting the old one and adding the new one in two float
// rounds.
void ShiftByTarget(Kernel::JointState& joint, const glm::vec3& target, bool add)
{
    const auto count = joint.count < 0 ? 0 : static_cast<std::size_t>(joint.count);
    for (std::size_t segment = 0; segment < count && segment < joint.points.size(); ++segment)
        for (auto& point : joint.points[segment])
            for (int axis = 0; axis < 3; ++axis)
                point[axis] = add ? F32(D(target[axis]) + D(point[axis])) : F32(D(point[axis]) - D(target[axis]));
}

// 0x536073..0x5364d2: 10f/0, /4 and /9 turn around the owner, radius 80 and height 120, 110 (or 140 for /9) above its
// +0x10 + 10. /4 and /9 live while the owner has 8 or 0x2000000 in +0x78. The subtypes without a case (0xa onward or
// negative, which no caller creates) do the same without shifting the segments or moving: the owner, the target, the
// counter access and the direction, and they go to the tail (0x536452).
Core::Expected<void, std::string> StepTheRing(Kernel::JointState& joint, const JointKernels::StepServices& services)
{
    const bool ring = joint.subtype == 0 || joint.subtype == 4 || joint.subtype == 9;
    const auto* owner = JointKernels::ActorOwner(joint);
    if (owner == nullptr)
        return Core::Unexpected(std::format("0x536076: falta el personaje dueño del joint 0x10f/{}", joint.subtype));
    if (!owner->alive)
    {
        joint.life = 0;
        joint.alive = false;
        return {}; // 0x536088: goes on to the tail and the life.
    }
    if (joint.subtype == 4 || joint.subtype == 9)
    {
        constexpr std::uint32_t BoundFlag = 8;
        constexpr std::uint32_t BlessedFlag = 0x2000000;
        if ((owner->flags78 & BoundFlag) == 0 && (owner->flags78 & BlessedFlag) == 0)
        {
            joint.life = 0;
            joint.alive = false;
            return {};
        }
        joint.life = 100; // 0x5360c4
    }
    // 0x5360ce..0x536185: only 0, 4 and 9 shift the segments.
    if (ring)
        ShiftByTarget(joint, joint.targetPosition, false);
    joint.targetPosition = owner->position;
    joint.targetPosition.z = F32(D(owner->position.z) + 10);
    if (ring)
        ShiftByTarget(joint, joint.targetPosition, true);
    // 0x536187..0x536388: the step counter access (0x7d3a0f0), like the fairy.
    if (services.cloth == nullptr || services.random == nullptr)
        return Core::Unexpected(
            std::format("0x536187: falta el contador compartido del joint 0x10f/{}", joint.subtype));
    const auto steps = std::bit_cast<std::uint32_t>(services.cloth->logicSteps);
    if (services.cloth->openCounterAccesses == 0)
        for (std::uint16_t draw = 0; draw < Models::SmallLogicalCloseRandoms; ++draw)
            static_cast<void>(services.random->Next());
    const auto index = static_cast<std::uint32_t>(services.index);
    constexpr std::uint32_t PhaseStride = 53731;
    const auto phase = std::bit_cast<std::int32_t>(index * PhaseStride + ((index & 1u) != 0 ? steps : 0u - steps));
    // 0x5363bf: the integer frequency (0.048), 0x53d1a0's with scale 1.
    const auto direction = Math::Detail::FaunaDirectionPC53(phase);
    if (!direction)
        return Core::Unexpected(
            std::format("0x536409: la dirección del joint 0x10f/{} excede el perfil PC53", joint.subtype));
    if (!ring)
        return {};                                      // 0x536452: to the tail.
    const double lift = joint.subtype == 9 ? 140 : 110; // 0x5364c9, 0x536491
    joint.position = {F32(D((*direction)[0]) * 80 + D(joint.targetPosition.x)),
                      F32(D((*direction)[1]) * 80 + D(joint.targetPosition.y)),
                      F32(D((*direction)[2]) * 120 + D(joint.targetPosition.z) + lift)};
    return {};
}

// 0x536005..0x53606e: 10f/8 turns 25 in z around its +0x24, appends the tail and rises 15.
Core::Expected<void, std::string> StepTheSpin(Kernel::JointState& joint)
{
    joint.angles.z = F32(D(joint.angles.z) + 25);
    const auto matrix = Math::OriginalAngleMatrix(joint.angles);
    const auto turned = Math::OriginalVectorRotate(joint.velocity, matrix);
    for (int axis = 0; axis < 3; ++axis)
        joint.position[axis] = F32(D(turned[axis]) + D(joint.pathIncrement[axis]));
    if (auto appended = AppendJointTail(joint, matrix); !appended.HasValue())
        return appended;
    joint.pathIncrement.z = F32(D(joint.pathIncrement.z) + 15);
    return {};
}

Core::Expected<void, std::string> ReleaseTheWave(const Kernel::JointState& joint,
                                                 const JointKernels::StepServices& services)
{
    constexpr std::int32_t WaveSubtype = 3;
    if (services.effects == nullptr || services.random == nullptr)
        return Core::Unexpected(std::format(
            "0x536626: el joint 0x10f/{} pide la tabla de efectos (0x518cf0) para la onda 0x6eb/3", joint.subtype));
    static_cast<void>(services.effects->CreateCastleShockWave({.type = Effects::ShockWaveEffect,
                                                               .position = joint.pathIncrement,
                                                               .angles = joint.angles,
                                                               .light = joint.light,
                                                               .subtype = WaveSubtype},
                                                              *services.random));
    return {};
}

// 0x536526..0x5366a7: 10f/5..7, three rounds per step. Each turns 10 in z, sets itself at its +0x24 plus the turned
// velocity and appends the tail. With the batch (+0x9eb) at 0, the y velocity brakes (0.95) to −10 below 10; past 40,
// it falls 20, turns −5 and widens 15. With a negative y: batch 40 of /5 and /6 releases the wave 0x6eb/3 (0x536626:
// 0x518cf0(0x6eb, +0x24, angles, light, 3, 0, −1, 0, 0, 0, 0), without rand(); full, nothing); the batch rises and, up
// to 20, the y goes back to −30 and the width to 40; then the +0x24 rises 5.
Core::Expected<void, std::string> StepTheRise(Kernel::JointState& joint, const JointKernels::StepServices& services)
{
    constexpr float Brake = std::bit_cast<float>(0x3f733333u);  // 0x6ba30c, 0.95
    constexpr float Floor = std::bit_cast<float>(0xc1200000u);  // 0x5365b3, −10
    constexpr float Fall = std::bit_cast<float>(0xc1f00000u);   // 0x536642, −30
    constexpr float Narrow = std::bit_cast<float>(0x42200000u); // 0x53664c, 40
    constexpr float Fade = std::bit_cast<float>(0x3f555555u);   // 0x6b8b98, 0.8333333
    constexpr std::uint8_t BurstVolley = 0x28;
    constexpr std::uint8_t FallingVolleys = 0x14;
    for (int turn = 0; turn < 3; ++turn)
    {
        joint.angles.z = F32(D(joint.angles.z) + 10);
        const auto matrix = Math::OriginalAngleMatrix(joint.angles);
        const auto turned = Math::OriginalVectorRotate(joint.velocity, matrix);
        for (int axis = 0; axis < 3; ++axis)
            joint.position[axis] = F32(D(turned[axis]) + D(joint.pathIncrement[axis]));
        if (auto appended = AppendJointTail(joint, matrix); !appended.HasValue())
            return appended;
        const std::uint8_t volley = joint.volley;
        if (volley == 0)
        {
            // 0x5365a0: FST stores the float and the comparison uses the retained product.
            const double braked = D(joint.velocity.y) * D(Brake);
            joint.velocity.y = F32(braked);
            if (braked < 10)
                joint.velocity.y = Floor;
        }
        if (volley > BurstVolley)
        {
            joint.velocity.y = F32(D(joint.velocity.y) - 20);
            joint.angles.z = F32(D(joint.angles.z) - 5);
            joint.width = F32(D(joint.width) + 15);
        }
        if (joint.velocity.y < 0)
        {
            if (volley == BurstVolley && joint.subtype <= 6)
                if (auto released = ReleaseTheWave(joint, services); !released.HasValue())
                    return released;
            joint.volley = static_cast<std::uint8_t>(joint.volley + 1);
            if (joint.volley < FallingVolleys)
            {
                joint.velocity.y = Fall;
                joint.width = Narrow;
            }
            else
                joint.pathIncrement.z = F32(D(joint.pathIncrement.z) + 5);
        }
    }
    if (joint.life < 10)
        for (int channel = 0; channel < 3; ++channel)
            joint.light[channel] = F32(D(joint.light[channel]) * D(Fade));
    joint.width = F32(D(joint.width) - 5);
    return {};
}
// 0x535dbe..0x535ee4: 0x10f/2 of 0x2b (0x4f99fe). Without a live owner, it releases it and goes on to the tail. With
// it, the width is life · 3 and the position goes from the owner's hand (+0x194, the one 0x4f9a0d leaves) toward the
// target (+0x58) shifted by the direction of 0x53d1a0(17721 · slot, dir, 1.4f) · 300: with a = (life − 10) · 0.1
// between 0 and 1, (1 − a) · hand + a · point. The point's x adds the product without storing it as float.
Core::Expected<void, std::string> StepTheBeam(Kernel::JointState& joint, const JointKernels::StepServices& services)
{
    const auto* owner = JointKernels::ActorOwner(joint);
    if (owner == nullptr || !owner->alive)
    {
        joint.ownerContext = nullptr; // 0x535ee9
        return {};
    }
    constexpr double WidthPerLife = 3.0;                                                // 0x6b86b8
    constexpr std::int32_t FadeStart = 10;                                              // 0x535ddb
    constexpr double FadeRate = static_cast<double>(std::bit_cast<float>(0x3dcccccdu)); // 0x6b8a34, 0.1f
    joint.width = F32(static_cast<double>(joint.life) * WidthPerLife);
    const double fade = static_cast<double>(joint.life - FadeStart) * FadeRate;
    // 0x535df6..0x535e35: below 1 and not below 0, stored as float; otherwise 0 or 1.
    float near = 1.0f;
    if (fade < 1.0)
        near = fade >= 0.0 ? F32(fade) : 0.0f;
    const float far = F32(1.0 - D(near));
    // 0x535e3c..0x535e66 and 0x53d1a0..0x53d1f4: the step counter access (0x7d3a0f0), like the fairy.
    if (services.cloth == nullptr || services.random == nullptr)
        return Core::Unexpected(std::string("0x535e66: falta el contador compartido del joint 0x10f/2"));
    const auto steps = std::bit_cast<std::uint32_t>(services.cloth->logicSteps);
    if (services.cloth->openCounterAccesses == 0)
        for (std::uint16_t draw = 0; draw < Models::SmallLogicalCloseRandoms; ++draw)
            static_cast<void>(services.random->Next());
    constexpr std::uint32_t PhaseStride = 17721;                        // 0x535e4e..0x535e62
    constexpr float DirectionScale = std::bit_cast<float>(0x3fb33333u); // 0x535e3f, 1.4f
    const auto phase = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(services.index) * PhaseStride + steps);
    const auto direction = Math::Detail::ScaledFaunaDirectionPC53(phase, DirectionScale);
    if (!direction)
        return Core::Unexpected(std::string("0x535e66: la dirección del joint 0x10f/2 excede el perfil PC53"));
    constexpr double Reach = 300.0; // 0x6b8900
    const glm::vec3 point{F32(D((*direction)[0]) * Reach + D(joint.targetPosition.x)),
                          F32(D(F32(D((*direction)[1]) * Reach)) + D(joint.targetPosition.y)),
                          F32(D(F32(D((*direction)[2]) * Reach)) + D(joint.targetPosition.z))};
    const glm::vec3 hand = owner->skillHandPoint;
    for (int axis = 0; axis < 3; ++axis)
        joint.position[axis] = F32(D(far) * D(hand[axis]) + D(near) * D(point[axis]));
    return {};
}

Core::Expected<void, std::string> CreateTheRise(Kernel::JointState& joint, const Kernel::JointRequest& request)
{
    joint.drawEnabled = 1;
    joint.tailEnabled = false;
    joint.life = RiseLife;
    joint.maximumCount = RingPoints;
    joint.volley = 0;
    if (request.subtype == 5)
        joint.light = {1, 1, Tenth8};
    else if (request.subtype == 6)
        joint.light = {1, Tenth8, 1};
    else
        joint.light = {Tenth8, 1, 1};
    joint.texture = RiseTexture;
    joint.velocity = {0, RiseSpeed, 0};
    joint.pathIncrement = request.secondPosition;
    const auto matrix = Math::OriginalAngleMatrix(joint.angles);
    const auto turned = Math::OriginalVectorRotate(joint.velocity, matrix);
    for (int axis = 0; axis < 3; ++axis)
        joint.position[axis] = F32(D(turned[axis]) + D(joint.pathIncrement[axis]));
    joint.count = -1;
    // 0x53115b: the tail before the width, with the one left from the previous use.
    if (auto appended = AppendJointTail(joint, matrix); !appended.HasValue())
        return appended;
    return {};
}

void CreateTheSpin(Kernel::JointState& joint, const Kernel::JointRequest& request)
{
    joint.drawEnabled = 1;
    joint.tailEnabled = false;
    joint.light = {0.5f, 0.5f, 0.5f};
    joint.texture = SpinTexture;
    joint.velocity = {0, SpinSpeed, 0};
    joint.life = SpinLife;
    joint.maximumCount = RingPoints;
    joint.pathIncrement = request.secondPosition;
    const auto matrix = Math::OriginalAngleMatrix(joint.angles);
    const auto turned = Math::OriginalVectorRotate(joint.velocity, matrix);
    for (int axis = 0; axis < 3; ++axis)
        joint.position[axis] = F32(D(turned[axis]) + D(joint.pathIncrement[axis]));
}

} // namespace

Core::Expected<void, std::string> CreateAuraJoint(Kernel::JointState& joint, const Kernel::JointRequest& request)
{
    // 0x530edd: the target is the owner's +0x10, which must be present.
    const auto* owner = JointKernels::ActorOwner(joint);
    if (owner == nullptr || joint.ownerKind != Kernel::JointOwnerKind::Actor)
        return Core::Unexpected(
            std::format("0x530ee0: falta el personaje dueño del joint 0x10f/{} (0x530860)", request.subtype));
    joint.targetPosition = owner->position;
    switch (request.subtype)
    {
    case 0:
        joint.light = {1, 1, 1};
        joint.life = RingLife;
        joint.maximumCount = RingPoints;
        joint.texture = RingTexture;
        break;
    case 4:
    case 9:
        joint.light = {std::bit_cast<float>(0x3ecccccdu), Tenth8, std::bit_cast<float>(0x3e4ccccdu)};
        joint.life = BindingLife;
        joint.maximumCount = RingPoints;
        joint.texture = RingTexture;
        break;
    case 2:
        joint.targetPosition = request.secondPosition;
        joint.light = {1, std::bit_cast<float>(0x3e99999au), std::bit_cast<float>(0x3e99999au)};
        joint.life = BeamLife;
        joint.maximumCount = BeamPoints;
        joint.texture = BeamTexture;
        break;
    case 5:
    case 6:
    case 7:
        if (auto risen = CreateTheRise(joint, request); !risen.HasValue())
            return risen;
        break;
    case 8:
        CreateTheSpin(joint, request);
        break;
    default:
        break; // 0x53120e: only the width.
    }
    joint.width = request.scale;
    return {};
}

Core::Expected<void, std::string> StepAuraJoint(Kernel::JointState& joint, const JointKernels::StepServices& services)
{
    if (auto swapped = SwapByFenrir(joint, services.actors); !swapped.HasValue())
        return swapped;
    switch (joint.subtype)
    {
    case 2:
        return StepTheBeam(joint, services);
    case 5:
    case 6:
    case 7:
        return StepTheRise(joint, services);
    case 8:
        return StepTheSpin(joint);
    default:
        // 0x536073: 0, 4, 9 and those without a case.
        return StepTheRing(joint, services);
    }
}
} // namespace Client::Joints::JointFamilies
