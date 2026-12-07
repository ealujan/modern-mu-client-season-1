#include "Effects/BlastModelEffects.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Kernel/ModelEffectArguments.h"
#include "Maps/MapId.h"
#include "Math/Angles.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Models/Animation.h"
#include "Models/LogicalAccess.h"
#include "Math/OriginalRetainedMath.h"
#include "Math/OriginalRotation.h"
#include "Models/Skeleton.h"
#include "Math/Ftol.h"
#include "Effects/GameModelEffects.h"
#include "Kernel/JointRequest.h"
#include "Particles/KalimaParticleKernels.h"
#include "Kernel/KalimaWater.h"
#include "Effects/ModelEffects.h"
#include "Particles/Particles.h"
#include "Particles/SelectionParticleKernels.h"
#include "Particles/Sprites.h"
#include "Terrain/DynamicWorldLight.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Assets/ModelIds.h"
#include "Tables/ItemCode.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Effects
{
namespace
{
using Crt::CrtRandom;

constexpr std::int16_t ProtectionEffect = 0xe4;     // Protect1
constexpr std::int16_t FirstBigStoneEffect = 0xe5;  // BigStone1
constexpr std::int16_t SecondBigStoneEffect = 0xe6; // BigStone2
constexpr std::int16_t FirstIceRockEffect = 0xe7;   // 0xe7..0xe9, no model loaded
constexpr std::int16_t LastIceRockEffect = 0xe9;
constexpr std::int16_t MagicCircleEffect = 0xec; // MagicCircle1
constexpr std::int16_t FallingRockEffect = 0xf2;
constexpr std::int16_t SwordTrailEffect = 0xf3;     // drops one 0xf4 per step
constexpr std::int16_t SpinningItemEffect = 0xf4;   // the owner's item (0x52d620)
constexpr std::int16_t BlastEffect = 0xf5;          // Blast1
constexpr std::int16_t InfernoEffect = 0xf6;        // Inferno1
constexpr std::int16_t PiercingTrailEffect = 0x105; // Piercing
constexpr std::int16_t DeathStabEffect = 0x106;     // no model loaded
constexpr std::int16_t WaveForceEffect = 0x107;     // WaveForce
constexpr std::int16_t BlizzardEffect = 0x108;      // Blizzard
constexpr std::int16_t ShieldEffect = 0x109;        // Protect2
constexpr std::int16_t FirstGateDebrisEffect = 0x10c;
constexpr std::int16_t SecondGateDebrisEffect = 0x10d;
constexpr std::int16_t RidingSpearEffect = 0x10f; // RidingSpear1
constexpr std::int16_t ComboEffect = 0x112;
constexpr std::int16_t AirForceEffect = 0x113; // AirForce
constexpr std::int32_t BigStoneOwnerSubtype = 5;
constexpr std::int32_t PiercingChildSubtype = 1;
constexpr std::uint8_t NoAction = 0xff;
constexpr std::int16_t HiddenBlend = -2; // +0x64 at −2 (0xfffffffe)

using Math::D;
using Math::F32;

std::string Cut(std::string_view address, std::string_view what)
{
    return std::format("{}: {} (CL11)", address, what);
}

// +0x108 read live: an owner effect gives its fields; otherwise, the pointers lent by whoever created the effect.
const glm::vec3* OwnerPosition(const ModelEffect& effect)
{
    if (effect.owner.position != nullptr)
        return effect.owner.position;
    return effect.owner.effect != nullptr ? &effect.owner.effect->transform.position : nullptr;
}

const glm::vec3* OwnerAngles(const ModelEffect& effect)
{
    if (effect.owner.angles != nullptr)
        return effect.owner.angles;
    return effect.owner.effect != nullptr ? &effect.owner.effect->transform.angles : nullptr;
}

const bool* OwnerAlive(const ModelEffect& effect)
{
    if (effect.owner.alive != nullptr)
        return effect.owner.alive;
    return effect.owner.effect != nullptr ? &effect.owner.effect->alive : nullptr;
}

const bool* OwnerSeen(const ModelEffect& effect)
{
    if (effect.owner.seen != nullptr)
        return effect.owner.seen;
    return effect.owner.effect != nullptr ? &effect.owner.effect->seen : nullptr;
}

Core::Expected<void, std::string> FollowTheOwner(ModelEffect& effect, std::string_view address)
{
    const glm::vec3* position = OwnerPosition(effect);
    if (position == nullptr)
        return Core::Unexpected(Cut(address, std::format("el efecto {:#x}/{} lee la posición de su dueño (+0x108), "
                                                         "que MuRet no tiene",
                                                         effect.type, effect.subtype)));
    effect.transform.position = *position;
    return {};
}

glm::vec3 Rotated(const glm::vec3& vector, const glm::vec3& angles)
{
    return Math::OriginalVectorRotate(vector, Math::OriginalAngleMatrix(angles));
}

void AddTo(glm::vec3& target, const glm::vec3& offset)
{
    for (int axis = 0; axis < 3; ++axis)
        target[axis] = F32(D(offset[axis]) + D(target[axis]));
}

// The own record opened (0x4e79a0) and closed (0x40f370): the close that leaves the depth at 0 spends its 3848
// rand(). `inside` runs with the record open.
template <typename Inside>
Core::Expected<void, std::string> WithTheOwnRecord(const BlastEffectServices& services, CrtRandom& random,
                                                   std::string_view address, Inside inside)
{
    if (services.ownRecordDepth == nullptr || services.ownRecordCount == nullptr)
        return Core::Unexpected(Cut(address, "el alta abre el registro propio (0x7681eb4), que no llegó"));
    const Models::LogicalAccess access(*services.ownRecordDepth, random, Models::OwnRecordCloseRandoms);
    inside(*services.ownRecordCount);
    return {};
}

Core::Expected<void, std::string> AskTheJoint(const BlastEffectServices& services, const Kernel::JointRequest& request,
                                              bool effectOwner, std::string_view address)
{
    if (!services.joint)
        return Core::Unexpected(
            Cut(address, std::format("el joint {:#x}/{} (0x530860) no tiene la tabla", request.type, request.subtype)));
    if (auto made = services.joint(request, effectOwner); !made.HasValue())
        return Core::Unexpected(std::format("{}: {}", address, made.Error()));
    return {};
}

Core::Expected<void, std::string> HitTheTargets(const BlastEffectServices& services, const ModelEffect& effect,
                                                float radius, std::string_view address)
{
    if (!services.skillHits)
        return Core::Unexpected(Cut(address, "0x517a20 (los blancos de la skill) no llegó"));
    return services.skillHits(effect, radius);
}

// 0x519fc9..0x51a101 with subtype 1: the 0x105 that the 0x106 creates when going back to 0x518d0a.
Core::Expected<void, std::string> BeginThePiercingChild(ModelEffect& child, const BlastEffectServices& services)
{
    constexpr std::int32_t ChildLife = 100;
    constexpr float ChildScale = 24.0f; // 0x41c00000
    constexpr std::int32_t JointKey = 0x1e, NoTarget = -1;
    constexpr std::int32_t TrailJoint = 0x610;
    constexpr Audio::SoundId TrailSound = Sound::AquaFlashSound;
    child.life = ChildLife;
    child.objectState.blendMesh = 0;
    child.objectState.light = 1.0f;
    child.turnDirection = 0.0f;
    child.objectState.hiddenMesh = 0;
    child.transform.scale = ChildScale;
    for (std::int32_t subtype = 0; subtype < 4; ++subtype)
    {
        const Kernel::JointRequest request{TrailJoint,
                                           child.transform.position,
                                           child.transform.position,
                                           child.transform.angles,
                                           subtype,
                                           &child,
                                           child.transform.scale,
                                           JointKey,
                                           child.subtype,
                                           0,
                                           NoTarget};
        if (auto made = AskTheJoint(services, request, true, "0x51a08a"); !made.HasValue())
            return made;
    }
    if (!services.sound)
        return Core::Unexpected(Cut("0x51a0f9", "el sonido 0x7a (0x41ed10) no llegó"));
    services.sound(TrailSound);
    child.transform.scale = 1.0f; // 0x51a101
    return {};
}

// 0x518e66..0x518f05 and the return to 0x518d0a with the 0x105 of the same subtype.
Core::Expected<void, std::string> BeginTheDeathStab(ModelEffects& effects, ModelEffect& effect,
                                                    const BlastEffectServices& services)
{
    constexpr std::int32_t StabLife = 30;
    constexpr glm::vec3 Offset{-10.0f, -60.0f, 135.0f}; // 0xc1200000, 0xc2700000, 0x43070000
    constexpr float StabScale = 0.8f;                   // 0x3f4ccccd
    constexpr float Thrust = -70.0f;                    // 0xc28c0000
    effect.speed = 1.0f;
    effect.life = StabLife;
    AddTo(effect.transform.position, Rotated(Offset, effect.transform.angles));
    effect.transform.scale = StabScale;
    effect.velocity.y = Thrust;
    if (effect.subtype != PiercingChildSubtype)
        return Core::Unexpected(
            Cut("0x518f05", std::format("el 0x105/{} del 0x106 no es de este lote", effect.subtype)));
    // 0x518eb3..0x518eee: this effect's position and angles, its light (+0xf4, at [EBP + 0x30]), its subtype, itself as
    // owner, +0x8a at −1, the bytes at 0 and scale 0.
    const Kernel::ModelEffectArguments child{.type = PiercingTrailEffect,
                                             .position = effect.transform.position,
                                             .angles = effect.transform.angles,
                                             .light = effect.light,
                                             .subtype = effect.subtype,
                                             .owner = &effect,
                                             .key = 0xffff,
                                             .byte89 = 0,
                                             .byte88 = 0,
                                             .byte1bd = 0,
                                             .scale = 0.0f};
    const auto slot = effects.Begin(child);
    if (!slot)
        return {};
    ModelEffect& trail = effects.Effects()[*slot];
    trail.owner.effect = &effect;
    return BeginThePiercingChild(trail, services);
}

// 0x5192ed..0x5193d6 and 0x5193db..: the 0xf5 falls from above with the joint 0x618/5 and copies the count +0xf04.
Core::Expected<void, std::string> BeginTheBlast(ModelEffect& effect, CrtRandom& random,
                                                const BlastEffectServices& services)
{
    constexpr std::int32_t BlastLife = 30;
    constexpr double Tenth = Math::TenthAsDouble; // 0x6b87b8
    constexpr double Fall = -50.0;                // 0x6ba1f8
    constexpr float BlastPitch = 20.0f;           // 0x41a00000
    constexpr float JointScale = 100.0f;          // 0x42c80000
    effect.life = BlastLife;
    effect.objectState.blendMesh = 0;
    effect.transform.scale = F32(static_cast<double>((random.Next() & 7) + 10) * Tenth);
    glm::vec3& position = effect.transform.position;
    position.x = F32(static_cast<double>(random.Next() % 100 + 200) + D(position.x));
    position.y = F32(static_cast<double>(random.Next() % 100 - 50) + D(position.y));
    position.z = F32(static_cast<double>(random.Next() % 500 + 300) + D(position.z));
    effect.velocity.x = 0.0f;
    effect.velocity.y = 0.0f;
    effect.velocity.z = F32(Fall - static_cast<double>(random.Next() % 50));
    effect.transform.angles = {0.0f, BlastPitch, 0.0f};
    effect.point40 = position;
    const Kernel::JointRequest request{0x618, position, position, effect.transform.angles, 5, &effect, JointScale, -1,
                                       0,     0,        -1};
    if (auto made = AskTheJoint(services, request, true, "0x5193d6"); !made.HasValue())
        return made;
    return WithTheOwnRecord(services, random, "0x5193db", [&](const std::uint8_t& count) { effect.word8c = count; });
}

// 0x519943 and 0x5199ff: +0x58 with the argument's byte +0x89, +0x89 and +0x8a back, +0xec and the scale from the
// signed WORD +0x8a.
void KeyTheInferno(ModelEffect& effect, std::uint16_t key, std::uint8_t byte89, std::int32_t life)
{
    constexpr double Hundredth = Math::HundredthAsDouble; // 0x6b86c0
    const double signedKey = static_cast<double>(static_cast<std::int16_t>(key));
    effect.life = life;
    effect.objectState.hiddenMesh = static_cast<std::int16_t>(byte89);
    effect.byte89 = 0;
    effect.disturbanceState = 0xffff;
    effect.flagEc = F32(signedKey);
    effect.transform.scale = F32(signedKey * Hundredth);
}

// 0x5198cd..0x519a46: the 0xf6 by its subtype.
void ShapeTheInferno(ModelEffect& effect, std::uint16_t key, std::uint8_t byte89)
{
    constexpr float InfernoScale = 0.9f; // 0x3f666666
    constexpr float HalfSpeed = 0.5f;    // 0x3f000000
    constexpr glm::vec3 Gray{0.8f, 0.8f, 0.8f};
    using Math::Tenth;
    effect.objectState.blendMesh = HiddenBlend;
    effect.transform.scale = InfernoScale;
    effect.speed = HalfSpeed;
    switch (effect.subtype)
    {
    case 0:
    case 5:
        effect.light = Gray;
        effect.life = 15;
        break;
    case 1:
        effect.light = {1.0f, 0.5f, 0.2f};
        effect.life = 35;
        break;
    case 2:
        KeyTheInferno(effect, key, byte89, 12);
        effect.objectState.light = Tenth;
        break;
    case 3:
        effect.light = Gray;
        effect.life = 4;
        effect.objectState.hiddenMesh = 1;
        effect.transform.scale = 0.02f; // 0x3ca3d70a
        effect.speed = 1.0f;
        effect.transform.angles = {90.0f, 0.0f, 0.0f};
        break;
    case 4:
        effect.light = Gray;
        effect.life = 35;
        effect.objectState.hiddenMesh = 1;
        effect.transform.scale = Tenth;
        effect.turnDirection = 0.0f;
        break;
    case 6:
        KeyTheInferno(effect, key, byte89, 5);
        effect.speed = Tenth;
        effect.objectState.light = Tenth;
        break;
    default:
        break;
    }
}

// 0x5198cd..0x519a46 and 0x519a49..0x519e9e: the 0xf6 by its subtype and, with the hero as owner and subtype 0 or 1,
// the count +0xf04 in +0x8c and the targets within 400.
Core::Expected<void, std::string> BeginTheInferno(ModelEffect& effect, std::uint16_t key, std::uint8_t byte89,
                                                  CrtRandom& random, const BlastEffectServices& services)
{
    ShapeTheInferno(effect, key, byte89);
    // 0x519a49..0x519a60: the owner against the published hero (0x743a170) and then the subtype; from subtype 2 both
    // exits go to 0x51db73, so the hero only decides below 2.
    if (effect.subtype >= 2)
        return {};
    if (services.hero == nullptr)
        return Core::Unexpected(Cut("0x519a4f", "el 0xf6 compara su dueño con el héroe publicado (0x743a170)"));
    if (effect.ownerContext != services.hero)
        return {};
    if (auto copied =
            WithTheOwnRecord(services, random, "0x519a66", [&](const std::uint8_t& count) { effect.word8c = count; });
        !copied.HasValue())
        return copied;
    constexpr float HitRadius = 400.0f; // 0x43c80000
    return HitTheTargets(services, effect, HitRadius, "0x519e9e");
}

// 0x51bccb..0x51be7a.
Core::Expected<void, std::string> BeginTheBlizzard(ModelEffect& effect, CrtRandom& random,
                                                   const BlastEffectServices& services)
{
    if (effect.subtype == 1)
    {
        effect.objectState.blendMesh = HiddenBlend;
        effect.life = 20;
        effect.speed = 0.0f;
        return {};
    }
    if (effect.subtype != 0 && effect.subtype != 2)
        return {};
    constexpr double Spread = 150.0, Height = 600.0, Ahead = 100.0; // 0x6b87ac, 0x6b8c08, 0x6b86b4
    constexpr float Fall = -20.0f;                                  // 0xc1a00000
    effect.objectState.blendMesh = HiddenBlend;
    effect.life = random.Next() % 15 + 15;
    effect.turnDirection = Fall;
    effect.speed = static_cast<float>(random.Next() % 360);
    effect.light = glm::vec3(0.0f);
    effect.transform.scale = 0.5f;
    effect.turnDirection = F32(D(effect.turnDirection) - static_cast<double>(random.Next() % 30 + 10));
    glm::vec3& position = effect.transform.position;
    position.x = F32(static_cast<double>(random.Next() % 300) + D(position.x) - Spread);
    position.y = F32(static_cast<double>(random.Next() % 300) + D(position.y) - Spread);
    position.z = F32(D(position.z) + Height);
    position.x = F32(D(position.x) + Ahead);
    effect.start = position;
    if (effect.subtype != 2)
        return {};
    constexpr double JointBase = 60.0; // 0x6b86cc
    const auto ice = [&]() -> Core::Expected<void, std::string>
    {
        const float scale = F32(static_cast<double>(random.Next() % 10) + JointBase);
        const Kernel::JointRequest request{0x615, position, position, effect.transform.angles, 4, &effect, scale, -1,
                                           0,     0,        -1};
        return AskTheJoint(services, request, true, "0x51be22");
    };
    if (auto made = ice(); !made.HasValue())
        return made;
    if (random.Next() % 2 != 0)
        return {};
    return ice();
}

// 0x51b99f..0x51bafa: the Blood Castle gate stones 0x10c and 0x10d.
void BeginTheGateDebris(ModelEffect& effect, CrtRandom& random)
{
    constexpr double Tenth = Math::TenthAsDouble;        // 0x6b87b8
    constexpr double Lift = 50.0;                        // 0x6b86b0
    constexpr double Shrink = static_cast<double>(0.6f); // 0x6b8a20
    const glm::vec3 push{0.0f, F32(static_cast<double>((random.Next() & 127) + 64) * Tenth), 0.0f};
    glm::vec3& position = effect.transform.position;
    position.z = F32(D(position.z) + Lift);
    effect.life = (random.Next() & 15) + 32;
    effect.transform.scale = F32(static_cast<double>((random.Next() & 3) + 8) * Tenth);
    glm::vec3& angles = effect.transform.angles;
    angles.z = static_cast<float>(random.Next() % 360);
    effect.velocity = Rotated(push, angles);
    effect.turnDirection = static_cast<float>(random.Next() % 5 + 2);
    if (effect.type == FirstGateDebrisEffect && effect.subtype == 0)
    {
        effect.subtype = 1;
        effect.turnDirection = F32(static_cast<double>(random.Next() % 5) + D(effect.turnDirection));
    }
    else if (effect.subtype == 2)
    {
        effect.transform.scale = F32(D(effect.transform.scale) * Shrink);
    }
    angles.x = static_cast<float>(random.Next() % 360);
    angles.y = static_cast<float>(random.Next() % 360);
    angles.z = static_cast<float>(random.Next() % 360);
    effect.previousPosition = position;
}

Core::Expected<void, std::string> BeginTheProtection(ModelEffect& effect)
{
    // 0x519fae.
    effect.life = 10000;
    effect.speed = 0.3f;
    effect.objectState.blendMesh = 0;
    return {};
}

Core::Expected<void, std::string> BeginTheBigStone(ModelEffect& effect, CrtRandom& random)
{
    // 0x51b3b0..0x51b41e: the start where it was born and the position, the owner's.
    constexpr double Tenth = Math::TenthAsDouble; // 0x6b87b8
    effect.life = 60;
    effect.transform.scale = F32(static_cast<double>((random.Next() & 3) + 8) * Tenth);
    effect.start = effect.transform.position;
    return FollowTheOwner(effect, "0x51b3fd");
}

Core::Expected<void, std::string> BeginTheIceRock(ModelEffect& effect, CrtRandom& random)
{
    // 0x519f56..0x519fa2.
    constexpr double Tenth = Math::TenthAsDouble;   // 0x6b87b8
    constexpr double Forward = -15.0, Down = -30.0; // 0x6b8934, 0x6ba1f4
    effect.life = 100;
    effect.transform.scale = F32(static_cast<double>(random.Next() % 10 + 4) * Tenth);
    effect.velocity.x = 0.0f;
    effect.velocity.y = F32(Forward / D(effect.transform.scale));
    effect.velocity.z = F32(Down / D(effect.transform.scale));
    effect.subtype = 1;
    return {};
}

Core::Expected<void, std::string> BeginTheMagicCircle(ModelEffect& effect)
{
    // 0x519eec..0x519f46.
    constexpr float CircleScale = 0.7f; // 0x3f333333
    effect.life = 30;
    effect.transform.scale = CircleScale;
    effect.objectState.blendMesh = HiddenBlend;
    if (effect.subtype == 2)
    {
        effect.life = 15;
        effect.speed = 0.3f;
        effect.transform.scale = CircleScale;
    }
    else if (effect.subtype == 1)
    {
        effect.life = 20;
        effect.speed = 0.1f;
        effect.objectState.hiddenMesh = 0;
    }
    else
    {
        effect.speed = 0.1f;
    }
    return {};
}

Core::Expected<void, std::string> BeginTheFallingRock(ModelEffect& effect)
{
    // 0x519eb3..0x519edc.
    effect.life = 50;
    effect.transform.scale = 0.8f;
    effect.speed = 1.0f;
    effect.transform.angles.x = 0.0f;
    effect.objectState.blendMesh = 0;
    effect.velocity.y = -50.0f;
    effect.turnDirection = -10.0f;
    return {};
}

Core::Expected<void, std::string> BeginTheSwordTrail(ModelEffect& effect, CrtRandom& random,
                                                     const BlastEffectServices& services)
{
    // 0x51a625..0x51a64e: the record opened, its count +0xf04 one step more (it wraps) and closed.
    effect.life = 5;
    return WithTheOwnRecord(services, random, "0x51a638", [](std::uint8_t& count) { ++count; });
}

Core::Expected<void, std::string> BeginTheSpinningItem(ModelEffect& effect, CrtRandom& random,
                                                       const BlastEffectServices& services)
{
    // 0x51a65a and 0x51a1b6: the count +0xf04 in +0x8c.
    effect.life = 25;
    return WithTheOwnRecord(services, random, "0x51a1b6", [&](const std::uint8_t& count) { effect.word8c = count; });
}

Core::Expected<void, std::string> BeginTheWaveForce(ModelEffect& effect, std::uint16_t key)
{
    // 0x519884..0x5198c1.
    constexpr double Hundredth = Math::HundredthAsDouble; // 0x6b86c0
    effect.objectState.blendMesh = HiddenBlend;
    effect.speed = 0.5f;
    effect.life = 12;
    effect.byte89 = 0;
    effect.disturbanceState = 0xffff;
    effect.transform.scale = F32(static_cast<double>(static_cast<std::int16_t>(key)) * Hundredth);
    effect.objectState.light = 0.1f;
    return {};
}

Core::Expected<void, std::string> BeginTheShield(ModelEffect& effect)
{
    // 0x51921a.
    effect.life = 20;
    effect.objectState.blendMesh = 0;
    effect.objectState.light = 1.0f;
    return {};
}

Core::Expected<void, std::string> BeginTheRidingSpear(ModelEffect& effect)
{
    // 0x519232..0x51926a: the yaw speed with the x87's FSIN and FCOS.
    constexpr double Radians = Math::DegreesToRadiansAsDouble; // 0x6b8cf8
    effect.life = 20;
    effect.transform.scale = 1.5f;
    const double argument = D(effect.transform.angles.z) * Radians;
    const auto sine = Math::Detail::SineProductPC53(argument, 5.0f);
    const auto cosine = Math::Detail::CosineDoubleProductPC53(argument, -5.0);
    if (!sine || !cosine)
        return Core::Unexpected(Cut("0x51924b", "el yaw del 0x10f no cabe en el perfil PC53"));
    effect.velocity.x = F32(*sine);
    effect.velocity.y = F32(*cosine);
    return {};
}

Core::Expected<void, std::string> BeginTheCombo(ModelEffect& effect, CrtRandom& random,
                                                const BlastEffectServices& services)
{
    // 0x51bf73..0x51c00d: with subtype 0, sixty joints 0x5ac/0 without an owner (the length, before each one).
    effect.life = 20;
    effect.turnDirection = 0.1f;
    effect.objectState.blendMesh = HiddenBlend;
    effect.objectState.light = 1.0f;
    effect.transform.angles = glm::vec3(0.0f);
    effect.start = effect.transform.position;
    effect.transform.position.z = F32(D(effect.transform.position.z) + 50.0);
    if (effect.subtype != 0)
        return {};
    constexpr int Rays = 60;
    for (int ray = 0; ray < Rays; ++ray)
    {
        const auto length = static_cast<float>(random.Next() % 40 + 70);
        const Kernel::JointRequest request{0x5ac,
                                           effect.transform.position,
                                           effect.transform.position,
                                           effect.transform.angles,
                                           0,
                                           nullptr,
                                           length,
                                           -1,
                                           0,
                                           0,
                                           -1};
        if (auto made = AskTheJoint(services, request, false, "0x51c004"); !made.HasValue())
            return made;
    }
    return {};
}

Core::Expected<void, std::string> BeginTheAirForce(ModelEffect& effect)
{
    // 0x51c016..0x51c051.
    if (effect.subtype == 0)
    {
        effect.life = 15;
        effect.objectState.light = 1.0f;
        effect.transform.scale = 0.6f;
    }
    else if (effect.subtype == 1)
    {
        effect.life = 20;
        effect.objectState.light = 1.0f;
        effect.transform.scale = 1.2f;
    }
    return {};
}

Core::Expected<void, std::string> BeginTheFlameRing(ModelEffect& effect)
{
    // 0x51eca0..0x51ecda: the /1 and the /2.
    effect.life = 10;
    effect.transform.angles = glm::vec3(0.0f);
    return {};
}

// 0x518e3c: one case per type of the batch.
Core::Expected<void, std::string> BeginTheCase(ModelEffects& effects, ModelEffect& effect,
                                               const Kernel::ModelEffectArguments& arguments, CrtRandom& random,
                                               const BlastEffectServices& services)
{
    const std::int16_t type = effect.type;
    if (type == ProtectionEffect)
        return BeginTheProtection(effect);
    if (type == FirstBigStoneEffect || type == SecondBigStoneEffect)
        return BeginTheBigStone(effect, random);
    if (type >= FirstIceRockEffect && type <= LastIceRockEffect)
        return BeginTheIceRock(effect, random);
    if (type == MagicCircleEffect)
        return BeginTheMagicCircle(effect);
    if (type == FallingRockEffect)
        return BeginTheFallingRock(effect);
    if (type == SwordTrailEffect)
        return BeginTheSwordTrail(effect, random, services);
    if (type == SpinningItemEffect)
        return BeginTheSpinningItem(effect, random, services);
    if (type == BlastEffect)
        return BeginTheBlast(effect, random, services);
    if (type == InfernoEffect)
        return BeginTheInferno(effect, arguments.key, arguments.byte89, random, services);
    if (type == DeathStabEffect)
        return BeginTheDeathStab(effects, effect, services);
    if (type == PiercingTrailEffect)
        return BeginThePiercingChild(effect, services);
    if (type == WaveForceEffect)
        return BeginTheWaveForce(effect, arguments.key);
    if (type == BlizzardEffect)
        return BeginTheBlizzard(effect, random, services);
    if (type == ShieldEffect)
        return BeginTheShield(effect);
    if (type == FirstGateDebrisEffect || type == SecondGateDebrisEffect)
    {
        BeginTheGateDebris(effect, random);
        return {};
    }
    if (type == RidingSpearEffect)
        return BeginTheRidingSpear(effect);
    if (type == ComboEffect)
        return BeginTheCombo(effect, random, services);
    if (type == AirForceEffect)
        return BeginTheAirForce(effect);
    if (type == FlameJetEffect)
        return BeginTheFlameRing(effect);
    return Core::Unexpected(Cut("0x518e3c", std::format("el alta del efecto {:#x} no es de este lote", type)));
}

// 0x52cb98..0x52cd9d: the tail. `straight` is the 0x10f's 0x51fc80(effect, 0); `lifeOnly`, the jump to 0x52cd94.
enum class Tail : std::uint8_t
{
    Rotated,
    Straight,
    LifeOnly,
    None
};

void FinishTheStep(ModelEffect& effect, const Models::Skeleton* skeleton, const ModelEffectStepServices& services,
                   Tail tail, const glm::vec3& before)
{
    if (tail == Tail::None)
    {
        effect.previousPosition = before;
        return;
    }
    if (tail != Tail::LifeOnly)
    {
        constexpr std::int16_t FirstAnimatedModel = static_cast<std::int16_t>(Assets::FirstAnimatedModel),
                               LastAnimatedModel = static_cast<std::int16_t>(Assets::AnimatedModelsEnd);
        if (effect.type >= FirstAnimatedModel && effect.type < LastAnimatedModel)
        {
            // 0x52cc21: the action in the model's table; 0x4ec200 with +0xd8 and, when done, the keys and 0xff.
            if (services.publishAction)
                services.publishAction(static_cast<std::uint16_t>(effect.type), effect.animation.action);
            if (effect.animation.action != NoAction && skeleton != nullptr &&
                effect.animation.action < skeleton->actions.size())
            {
                const Models::ActionInfo& action = skeleton->actions[effect.animation.action];
                if (Models::AdvanceAnimation(effect.animation, action, effect.speed, Models::AnimationScene::Other))
                {
                    effect.animation.frame = static_cast<float>(action.keyCount);
                    effect.animation.action = NoAction;
                }
            }
        }
        // 0x51fc80: with 1, the velocity turned by the angles (0x51fc91..0x51fcdf); with 0, unturned (0x51fce7).
        AddTo(effect.transform.position,
              tail == Tail::Rotated ? Rotated(effect.velocity, effect.transform.angles) : effect.velocity);
    }
    --effect.life;
    if (effect.life <= 0)
        effect.alive = false;
    effect.previousPosition = before;
}

Core::Expected<void, std::string> Light(const ModelEffectStepServices& services, const glm::vec3& position,
                                        const glm::vec3& color, std::int32_t radius, std::string_view address)
{
    return Terrain::AddDynamicLight(services.lighting, position, color, radius, address);
}

glm::vec3 Shade(float luminosity)
{
    constexpr double Shadow = -0.5; // 0x6ba298
    return glm::vec3(F32(D(luminosity) * Shadow));
}

Core::Expected<void, std::string> Emit(Particles::Particles& particles, std::int32_t type, const glm::vec3& position,
                                       const glm::vec3& angles, const glm::vec3& light, std::int32_t subtype,
                                       float scale, float worldClock, CrtRandom& random, std::string_view address)
{
    const auto created = particles.CreateChecked({type, position, angles, light, subtype, scale}, worldClock, random);
    if (!created.HasValue())
        return Core::Unexpected(Cut(address, std::format("la partícula {:#x}/{} (0x53fe70) no está portada ({})", type,
                                                         subtype, static_cast<int>(created.Error()))));
    return {};
}

Core::Expected<void, std::string> Sprite(const ModelEffectStepServices& services, std::uint16_t texture,
                                         const glm::vec3& position, float scale, const glm::vec3& light, float rotation,
                                         std::string_view address)
{
    if (services.sprites == nullptr)
        return Core::Unexpected(Cut(address, std::format("el sprite {:#x} (0x5491e0) no tiene la tabla", texture)));
    static_cast<void>(services.sprites->Create(texture, position, scale, light, rotation, 0));
    return {};
}

double Ground(const ModelEffectStepServices& services, const glm::vec3& position)
{
    return services.terrainHeight(position.x, position.y);
}

Core::Expected<void, std::string> NeedTheGround(const ModelEffectStepServices& services, std::string_view address)
{
    if (!services.terrainHeight)
        return Core::Unexpected(Cut(address, "el paso pide la altura del terreno (0x5f93c0)"));
    return {};
}

Core::Expected<void, std::string> NeedTheEffects(const ModelEffectStepServices& services, std::string_view address)
{
    if (services.effects == nullptr)
        return Core::Unexpected(Cut(address, "el paso pide la tabla de efectos (0x518cf0)"));
    return {};
}

// 0x5210e5..0x52124e: the 0xf5 falls; on touching the ground it drops six pebbles, the burst and the targets, and dies.
Core::Expected<void, std::string> StepTheBlast(ModelEffect& effect, float luminosity, Particles::Particles& particles,
                                               float worldClock, CrtRandom& random,
                                               const ModelEffectStepServices& services)
{
    if (auto ground = NeedTheGround(services, "0x5210f0"); !ground.HasValue())
        return ground;
    glm::vec3& position = effect.transform.position;
    const double height = Ground(services, position);
    if (height > D(position.z))
    {
        position.z = F32(height);
        effect.velocity = glm::vec3(0.0f);
        const glm::vec3 point{position.x, position.y, F32(D(position.z) + 80.0)}; // 0x6b9ffc
        constexpr int Chips = 6;
        for (int chip = 0; chip < Chips; ++chip)
        {
            const auto type = static_cast<std::int16_t>(FirstStoneChipEffect + random.Next() % 2);
            if (auto table = NeedTheEffects(services, "0x521175"); !table.HasValue())
                return table;
            static_cast<void>(
                services.effects->CreateStoneChip(type, position, effect.transform.angles, effect.light, random));
        }
        const glm::vec3 white(1.0f);
        if (auto made =
                Emit(particles, 0x600, point, effect.transform.angles, white, 0, 1.0f, worldClock, random, "0x5211a0");
            !made.HasValue())
            return made;
        if (auto made = Emit(particles, Particles::ExplosionParticle, point, effect.transform.angles, white, 0, 1.0f,
                             worldClock, random, "0x5211bf");
            !made.HasValue())
            return made;
        if (effect.ownerContext != nullptr && effect.ownerContext == services.hero)
        {
            if (!services.skillHits)
                return Core::Unexpected(Cut("0x5211f6", "0x517a20 (los blancos del 0xf5) no llegó"));
            constexpr float HitRadius = 150.0f; // 0x43160000
            if (auto hit = services.skillHits(effect, HitRadius); !hit.HasValue())
                return hit;
        }
        effect.alive = false;
    }
    effect.point40 = position;
    constexpr double Red = static_cast<double>(0.2f), Green = static_cast<double>(0.4f); // 0x6b8854, 0x6b87b4
    const glm::vec3 color{F32(D(luminosity) * Red), F32(D(luminosity) * Green), luminosity};
    return Light(services, position, color, 2, "0x521246");
}

// 0x5213d5..0x52147d: the 0xf6/5 rises and turns in blue, the /6 grows in orange.
Core::Expected<void, std::string> GlowTheInferno(ModelEffect& effect, float luminosity,
                                                 const ModelEffectStepServices& services)
{
    constexpr double Twentieth = Math::TwentiethAsDouble; // 0x6b8ad0
    glm::vec3& position = effect.transform.position;
    const double lum = D(luminosity);
    glm::vec3 color{};
    std::int32_t radius = 5;
    if (effect.subtype == 5)
    {
        position.z = F32(D(position.z) + 2.0);
        effect.transform.angles.z = F32(D(effect.transform.angles.z) + 20.0);
        effect.objectState.light = F32(static_cast<double>(effect.life) * Twentieth);
        color = {F32(lum * static_cast<double>(0.1f)), F32(lum * static_cast<double>(0.3f)),
                 F32(lum * static_cast<double>(0.8f))};
    }
    else
    {
        effect.transform.scale = F32(D(effect.transform.scale) + static_cast<double>(0.01f));          // 0x6b88d4
        effect.objectState.light = F32(static_cast<double>(effect.life) * static_cast<double>(0.02f)); // 0x6ba290
        color = {F32(lum * static_cast<double>(0.8f)), F32(lum * static_cast<double>(0.3f)),
                 F32(lum * static_cast<double>(0.1f))};
        radius = 2;
    }
    return Light(services, position, color, radius, "0x52147d");
}

// 0x521324..0x5214d1: the 0xf6 by its subtype.
Core::Expected<void, std::string> StepTheInferno(ModelEffect& effect, float luminosity,
                                                 const ModelEffectStepServices& services)
{
    const std::int32_t subtype = effect.subtype;
    glm::vec3& position = effect.transform.position;
    constexpr double Twentieth = Math::TwentiethAsDouble; // 0x6b8ad0
    if (subtype == 2)
    {
        effect.transform.scale = F32(D(effect.transform.scale) + static_cast<double>(0.04f)); // 0x6b8aec
    }
    else if (subtype == 3)
    {
        if (auto followed = FollowTheOwner(effect, "0x521342"); !followed.HasValue())
            return followed;
        const ModelEffect* owner = effect.owner.effect;
        const glm::vec3* grand = owner != nullptr ? OwnerPosition(*owner) : nullptr;
        if (grand == nullptr)
            return Core::Unexpected(Cut("0x52136c", "el 0xf6/3 lee la posición del dueño de su dueño, que MuRet no "
                                                    "tiene"));
        position.x = F32(D(grand->x) + 150.0); // 0x6b87ac
    }
    else if (subtype == 4)
    {
        if (auto followed = FollowTheOwner(effect, "0x521388"); !followed.HasValue())
            return followed;
        // 0x5213ac..0x5213cd: FST leaves the unrounded sum on the x87 stack for the product and z.
        const double scale = D(effect.transform.scale) + static_cast<double>(0.003f); // 0x6b89cc
        effect.transform.scale = F32(scale);
        const double rise = scale * 24.0 + D(effect.turnDirection); // 0x6ba294
        effect.turnDirection = F32(rise);
        position.z = F32(rise + D(position.z));
    }
    else if (subtype == 5 || subtype == 6)
    {
        if (auto lit = GlowTheInferno(effect, luminosity, services); !lit.HasValue())
            return lit;
    }
    // 0x521485.
    if (subtype >= 4)
        return {};
    effect.objectState.light = F32(static_cast<double>(effect.life) * Twentieth);
    if (subtype == 2)
        return {};
    return Light(services, position, Shade(luminosity), 5, "0x5214c9");
}

// 0x5214d6..0x5215a0.
Core::Expected<void, std::string> StepTheMagicCircle(ModelEffect& effect, float luminosity,
                                                     const ModelEffectStepServices& services)
{
    constexpr double Growth = static_cast<double>(0.01f); // 0x6b88d4
    if (effect.subtype == 2)
    {
        effect.transform.scale = F32(D(effect.transform.scale) + static_cast<double>(0.015f)); // 0x6b8a24
        if (auto followed = FollowTheOwner(effect, "0x5214ea"); !followed.HasValue())
            return followed;
        effect.light = {0.1f, 0.0f, 0.0f};
        return {};
    }
    if (effect.subtype == 1)
    {
        effect.transform.scale = F32(D(effect.transform.scale) + Growth);
        return Light(services, effect.transform.position, {luminosity, 0.0f, 0.0f}, 3, "0x521563");
    }
    // 0x521570: the owner's position and then the growth.
    if (auto followed = FollowTheOwner(effect, "0x521570"); !followed.HasValue())
        return followed;
    effect.transform.scale = F32(D(effect.transform.scale) + Growth);
    return {};
}

// 0x5215a5..0x5216d6: the rocks 0xe7..0xe9 fall outside the cells with bit 0x08; on touching the ground they shake the
// camera, drop five pieces 0xea/0xeb and die. Each step, the dust 0x5f2/3, without the tail.
Core::Expected<void, std::string> StepTheIceRock(ModelEffect& effect, Particles::Particles& particles, float worldClock,
                                                 CrtRandom& random, const ModelEffectStepServices& services)
{
    if (services.terrainAttributes == nullptr)
        return Core::Unexpected(Cut("0x5215e4", "la roca lee el atributo de su celda (0x7d0d348)"));
    glm::vec3& position = effect.transform.position;
    const std::int32_t cellY = Math::FtolLow(D(position.y)) / 100;
    const std::int32_t cellX = Math::FtolLow(D(position.x)) / 100;
    const auto index = Data::Terrain::CellIndex(static_cast<std::uint8_t>(cellX), static_cast<std::uint8_t>(cellY));
    constexpr std::uint16_t OpenBit = 0x08;
    if ((services.terrainAttributes->cells[index] & OpenBit) != OpenBit)
    {
        if (auto ground = NeedTheGround(services, "0x521601"); !ground.HasValue())
            return ground;
        const double height = Ground(services, position);
        if (height > D(position.z))
        {
            position.z = F32(height);
            effect.alive = false;
            // 0x521619: the shake's rand() comes before writing it.
            const int shake = random.Next() % 8 - 8;
            if (services.cameraShake == nullptr)
                return Core::Unexpected(Cut("0x52163e", "la roca escribe el temblor de la cámara (0x7d325c8)"));
            *services.cameraShake = F32(static_cast<double>(shake) * static_cast<double>(0.1f));
            constexpr int Shards = 5;
            for (int shard = 0; shard < Shards; ++shard)
            {
                // 0x52165e..0x521675: 0x518cf0(0xea + rand() % 2, position, angles, light, 0, nobody, −1, 0, 0, 0, 0).
                // In 0x51b659 the 0xea and 0xeb are not the 0xca (0x51b6d9): they take the pebbles' path
                // (0x51b72b..0x51b805), without +0x64, +0x68 or the 50 more in z, with five rand().
                const auto type = static_cast<std::int16_t>(0xea + random.Next() % 2);
                if (auto table = NeedTheEffects(services, "0x521675"); !table.HasValue())
                    return table;
                static_cast<void>(
                    services.effects->CreateStoneChip(type, position, effect.transform.angles, effect.light, random));
            }
        }
    }
    AddTo(position, effect.velocity);
    effect.transform.angles.x = F32(10.0 / D(effect.transform.scale) + D(effect.transform.angles.x)); // 0x6b87a8
    return Emit(particles, Particles::BreathParticle, position, effect.transform.angles, effect.light, 3, 1.0f,
                worldClock, random, "0x5216d6");
}

// 0x52186e: the 0xf4's alpha by its subtype.
void FadeTheSpinningItem(ModelEffect& effect)
{
    switch (effect.subtype)
    {
    case 1:
        effect.alpha = 0.6f;
        break;
    case 2:
        effect.alpha = 0.5f;
        break;
    case 3:
        effect.alpha = 0.4f;
        break;
    case 4:
        effect.alpha = 0.3f;
        break;
    default:
        break;
    }
}

// 0x521996..0x521bb6: in Kalima (0x18..0x1d or 0x24), a single spark with its four rand() (0x5219cc, 0x5219ec,
// 0x521a30 and 0x521a4c), 120 higher (0x6b86c8), and 0x53fe70(0x6f4, point, angles, (0.5; 0.5; 0.5), 3, 1, 0)
// (0x521aa3), which skips to the sprite (0x521bb6). Elsewhere, four sparks with the joint 0x617/0 each and the 0x5c5/0
// on the first.
Core::Expected<void, std::string> ScatterTheItemSparks(const ModelEffect& effect, bool kalima,
                                                       Particles::Particles& particles, float worldClock,
                                                       CrtRandom& random, const ModelEffectStepServices& services)
{
    const glm::vec3& position = effect.transform.position;
    const int sparks = kalima ? 1 : 4;
    for (int spark = 0; spark < sparks; ++spark)
    {
        glm::vec3 angles{static_cast<float>(random.Next() % 60 - 30), 0.0f, 0.0f};
        angles.z = static_cast<float>(random.Next() % 30 + 90);
        angles.x = F32(D(angles.x) + D(effect.transform.angles.x));
        angles.y = F32(D(angles.y) + D(effect.transform.angles.y));
        angles.z = F32(D(angles.z) + D(effect.transform.angles.z));
        glm::vec3 point = position;
        point.x = F32(static_cast<double>(random.Next() % 20 - 10) + D(point.x));
        point.y = F32(static_cast<double>(random.Next() % 20 - 10) + D(point.y));
        if (kalima)
        {
            constexpr std::int32_t FallSubtype = 3;
            constexpr glm::vec3 FallLight{0.5f}; // 0x521a68..0x521a76, 0x3f000000
            point.z = F32(D(point.z) + 120.0);
            if (auto made = Emit(particles, Particles::KalimaWaterfallLast, point, angles, FallLight, FallSubtype, 1.0f,
                                 worldClock, random, "0x521aa3");
                !made.HasValue())
                return made;
            break;
        }
        if (!services.joint)
            return Core::Unexpected(Cut("0x521b75", "el joint 0x617/0 (0x530860) no tiene la tabla"));
        const Kernel::JointRequest request{0x617, point, point, angles, 0, nullptr, 10.0f, -1, 0, 0, -1};
        if (auto made = services.joint(request); !made.HasValue())
            return Core::Unexpected(std::format("0x521b75: {}", made.Error()));
        if (spark == 0)
        {
            if (auto made =
                    Emit(particles, 0x5c5, point, angles, glm::vec3(1.0f), 0, 1.0f, worldClock, random, "0x521b9e");
                !made.HasValue())
                return made;
        }
    }
    return {};
}

// 0x52186e..0x521c57: the owner's item, spinning behind it, with the dust 0x5f2/3, the light, the joints 0x617/0 and
// the spark 0x5c5/0 (in Kalima, the 0x6f4/3), the sprite 0x5ac and, in Kalima, the wave.
Core::Expected<void, std::string> StepTheSpinningItem(ModelEffect& effect, float luminosity,
                                                      Particles::Particles& particles, float worldClock,
                                                      CrtRandom& random, const ModelEffectStepServices& services)
{
    FadeTheSpinningItem(effect);
    const glm::vec3* owner = OwnerPosition(effect);
    if (effect.itemType == nullptr || owner == nullptr)
        return Core::Unexpected(Cut("0x5218ac", "el 0xf4 lee +0x8c y la posición de su dueño, que MuRet no tiene"));
    const Tables::ItemCode item{*effect.itemType};
    const bool longItem =
        item >= Tables::FirstCodeOf(Tables::ItemGroup::Spears) && item < Tables::FirstCodeOf(Tables::ItemGroup::Bows);
    const glm::vec3 behind{0.0f, longItem ? -180.0f : -150.0f, 0.0f}; // 0xc3340000, 0xc3160000
    const glm::vec3 offset = Rotated(behind, effect.transform.angles);
    glm::vec3& position = effect.transform.position;
    for (int axis = 0; axis < 3; ++axis)
        position[axis] = F32(D(offset[axis]) + D((*owner)[axis]));
    effect.transform.angles.z = F32(D(effect.transform.angles.z) - 18.0); // 0x6b886c
    if (auto made = Emit(particles, Particles::BreathParticle, position, effect.transform.angles, effect.light, 3, 1.0f,
                         worldClock, random, "0x521960");
        !made.HasValue())
        return made;
    const float glow = F32(D(luminosity) * static_cast<double>(0.3f)); // 0x6b89dc
    if (auto lit = Light(services, position, glm::vec3(glow), 3, "0x521989"); !lit.HasValue())
        return lit;
    if (services.map == nullptr)
        return Core::Unexpected(Cut("0x52198e", "el 0xf4 lee el mapa (0x6c9dd0)"));
    // 0x5219ae: in Kalima the sprite rises 60 (0x42700000) instead of 20 (0x41a00000).
    const bool kalima = Maps::IsKalimaMap(*services.map);
    const double lift = kalima ? 60.0 : 20.0;
    if (auto scattered = ScatterTheItemSparks(effect, kalima, particles, worldClock, random, services);
        !scattered.HasValue())
        return scattered;
    const glm::vec3 above{position.x, position.y, F32(D(position.z) + lift)};
    if (auto made = Sprite(services, 0x5ac, above, 2.0f, {1.0f, 0.8f, 0.6f}, 0.0f, "0x521bf6"); !made.HasValue())
        return made;
    return {};
}

// 0x523974..0x523b3a with the 0xf2: the pebbles' step, without a particle (the type is neither 0xc8/0xc9 nor
// 0xca/0xea/0xeb), with the rand() % 10 of subtype 0 and of 12.
Core::Expected<void, std::string> StepTheFallingRock(ModelEffect& effect, CrtRandom& random,
                                                     const ModelEffectStepServices& services)
{
    const std::int32_t subtype = effect.subtype;
    const bool resting = subtype == 0 || subtype == 10 || subtype == 12;
    glm::vec3& position = effect.transform.position;
    AddTo(position, resting ? effect.velocity : Rotated(effect.velocity, effect.transform.angles));
    constexpr double Drag = static_cast<double>(0.9f); // 0x6b8a1c
    for (int axis = 0; axis < 3; ++axis)
        effect.velocity[axis] = F32(D(effect.velocity[axis]) * Drag);
    position.z = F32(D(position.z) + D(effect.turnDirection));
    if (!resting)
    {
        if (subtype != 1)
            effect.transform.angles.z = F32(D(effect.transform.angles.z) + 20.0); // 0x6b86d0
        effect.turnDirection = F32(D(effect.turnDirection) + 0.5);                // 0x6b882c
        return {};
    }
    effect.turnDirection = F32(D(effect.turnDirection) - 3.0); // 0x6b86b8
    if (auto ground = NeedTheGround(services, "0x523a80"); !ground.HasValue())
        return ground;
    const double height = Ground(services, position);
    double tilt = D(effect.transform.scale) * 32.0; // 0x6b883c
    if (height > D(position.z))
    {
        position.z = F32(height);
        effect.turnDirection = F32(D(effect.turnDirection) * -0.5); // 0x6ba298
        effect.life -= 4;
        tilt = D(effect.transform.scale) * 128.0; // 0x6b8844
    }
    effect.transform.angles.x = F32(D(effect.transform.angles.x) - tilt);
    if (subtype == 0 || subtype == 12)
        static_cast<void>(random.Next() % 10); // 0x523adb: no particle for the 0xf2.
    return {};
}

// 0x523d3a..0x523dd4: the 0x106 sometimes drops the breath 0x5f2/0, two fires 0x5d9/5 and the light.
Core::Expected<void, std::string> StepTheDeathStab(ModelEffect& effect, float luminosity,
                                                   Particles::Particles& particles, float worldClock, CrtRandom& random,
                                                   const ModelEffectStepServices& services)
{
    const glm::vec3 white(1.0f);
    const glm::vec3& position = effect.transform.position;
    if (random.Next() % 2 == 0)
    {
        if (auto made = Emit(particles, Particles::BreathParticle, position, effect.transform.angles, white, 0, 1.0f,
                             worldClock, random, "0x523d67");
            !made.HasValue())
            return made;
    }
    for (const std::string_view address : {"0x523d89", "0x523da2"})
    {
        if (auto made = Emit(particles, Particles::FireParticle, position, effect.transform.angles, white, 5, 1.0f,
                             worldClock, random, address);
            !made.HasValue())
            return made;
    }
    const float red = F32(D(luminosity) * static_cast<double>(0.6f));  // 0x6b8a20
    const float rest = F32(D(luminosity) * static_cast<double>(0.8f)); // 0x6b8a38
    return Light(services, position, {red, rest, rest}, 2, "0x523dd4");
}

// 0x523b8b..0x523d35 with subtype 1: the 0x106's trail follows its owner with the joint 0x614/3, the sprite 0x5fd and,
// in Kalima with the hero behind the owner, the wave.
Core::Expected<void, std::string> StepThePiercingChild(ModelEffect& effect, CrtRandom& random,
                                                       Kernel::KalimaWater* kalima,
                                                       const ModelEffectStepServices& services)
{
    const ModelEffect* owner = effect.owner.effect;
    if (owner == nullptr || !owner->alive)
    {
        effect.life = -1;
        return {};
    }
    effect.turnDirection = F32(D(effect.turnDirection) + 90.0); // 0x6b8948
    effect.transform.angles = owner->transform.angles;
    effect.copiedAngles = owner->transform.angles;
    effect.start = effect.transform.position;
    effect.transform.position = owner->transform.position;
    glm::vec3& position = effect.transform.position;
    if (!services.joint)
        return Core::Unexpected(Cut("0x523c78", "el joint 0x614/3 (0x530860) no tiene la tabla"));
    const Kernel::JointRequest request{0x614, position, position, effect.transform.angles, 3, nullptr, 20.0f, 7,
                                       0,     0,        -1};
    if (auto made = services.joint(request); !made.HasValue())
        return Core::Unexpected(std::format("0x523c78: {}", made.Error()));
    const auto rotation = static_cast<float>(random.Next() % 360);
    const float scale = F32(static_cast<double>((random.Next() & 7) + 8) * static_cast<double>(0.2f)); // 0x6b8854
    if (auto made = Sprite(services, 0x5fd, position, scale, glm::vec3(1.0f), rotation, "0x523cc8"); !made.HasValue())
        return made;
    if (services.map == nullptr)
        return Core::Unexpected(Cut("0x523cd0", "la estela 105/1 lee el mapa (0x6c9dd0)"));
    if (Maps::IsKalimaMap(*services.map) && owner->ownerContext != nullptr && owner->ownerContext == services.hero)
    {
        if (kalima == nullptr)
            return Core::Unexpected(Cut("0x523d24", "la estela 105/1 pide las ondas de Kalima (0x437860)"));
        constexpr double TileFactor = static_cast<double>(0.01f); // 0x6b86c0
        constexpr std::int32_t Radius = 2, Amplitude = -200;
        const auto tileY = Math::FtolLow(D(position.y) * TileFactor);
        const auto tileX = Math::FtolLow(D(position.x) * TileFactor);
        if (auto disturbed = kalima->Disturb(tileX, tileY, Radius, Amplitude, random); !disturbed.HasValue())
            return disturbed;
    }
    effect.copiedAngles.y = effect.turnDirection; // 0x523d2c
    return {};
}

// 0x5251df..0x525318: the gate stones 0x10c and 0x10d. One step in ten stops at 0x5252e6, like the 0x10a/0x10b: the
// dust 0x5f3/0 goes to [EBP − 0x28], a local that no path writes (Q-C1176, P-C232).
Core::Expected<void, std::string> StepTheGateDebris(ModelEffect& effect, Particles::Particles& particles,
                                                    CrtRandom& random, const ModelEffectStepServices& services)
{
    glm::vec3& position = effect.transform.position;
    AddTo(position, effect.velocity);
    constexpr double Brake = static_cast<double>(0.9f), Boost = static_cast<double>(1.1f); // 0x6b8a1c, 0x6b8830
    for (int axis = 0; axis < 3; ++axis)
        effect.velocity[axis] = F32(D(effect.velocity[axis]) * Brake);
    position.z = F32(D(position.z) + D(effect.turnDirection));
    if (effect.subtype == 1)
    {
        for (int axis = 0; axis < 3; ++axis)
            effect.velocity[axis] = F32(D(effect.velocity[axis]) * Boost);
    }
    effect.turnDirection = F32(D(effect.turnDirection) - 4.0); // 0x6b8a44
    if (auto ground = NeedTheGround(services, "0x52529b"); !ground.HasValue())
        return ground;
    const double height = Ground(services, position);
    double tilt = D(effect.transform.scale) * 16.0; // 0x6b8f00
    if (height > D(position.z))
    {
        position.z = F32(height);
        effect.turnDirection = F32(D(effect.turnDirection) * -0.5); // 0x6ba298
        effect.life -= 5;
        tilt = D(effect.transform.scale) * 128.0; // 0x6b8844
    }
    effect.transform.angles.x = F32(D(effect.transform.angles.x) - tilt);
    if (random.Next() % 10 != 0)
        return {};
    if (std::ranges::none_of(particles.All(), [](const Particles::Particle& particle) { return !particle.alive; }))
        return {};
    return Core::Unexpected(std::format("0x5252e6: el polvo 0x5f3/0 de la piedra {:#x} va en [EBP − 0x28] de "
                                        "0x5208a0, un local que ningún camino escribe (Q-C1176; la VM, P-C232)",
                                        effect.type));
}

// 0x52552d..0x525564 and 0x5257e8..0x525825: x and y, the start plus FSIN(r % 1000 · 0.01f) · `amplitude`.
Core::Expected<void, std::string> SwayTheBlizzard(ModelEffect& effect, CrtRandom& random, float amplitude,
                                                  std::string_view address)
{
    constexpr double Hundredth = Math::HundredthAsDouble; // 0x6b88d4
    for (int axis = 0; axis < 2; ++axis)
    {
        const double argument = static_cast<double>(random.Next() % 1000) * Hundredth;
        const auto sine = Math::Detail::SineProductPC53(argument, amplitude);
        if (!sine)
            return Core::Unexpected(Cut(address, "el seno del 0x108 no cabe en el perfil PC53"));
        effect.transform.position[axis] = F32(*sine + D(effect.start[axis]));
    }
    effect.transform.position.z = F32(D(effect.transform.position.z) + D(effect.turnDirection));
    effect.turnDirection = F32(D(effect.turnDirection) - static_cast<double>(random.Next() % 5));
    effect.start.x = F32(D(effect.start.x) - 10.0); // 0x6b87a8
    return {};
}

// 0x525602..0x52569a and 0x5258b3..0x52bfc6: the light plus 0.1f in the three channels and the sprites 0x5fd and
// 0x5ac.
Core::Expected<void, std::string> BrightenTheBlizzard(ModelEffect& effect, CrtRandom& random,
                                                      const ModelEffectStepServices& services,
                                                      std::string_view firstAddress, std::string_view secondAddress)
{
    effect.light = glm::vec3(F32(D(effect.light.x) + static_cast<double>(0.1f)));
    const auto rotation = static_cast<float>(random.Next() % 360);
    const float scale = F32(static_cast<double>((random.Next() & 3) + 4) * static_cast<double>(0.2f));
    if (auto made = Sprite(services, 0x5fd, effect.transform.position, scale, effect.light, rotation, firstAddress);
        !made.HasValue())
        return made;
    const auto spin = static_cast<float>(random.Next() % 360);
    return Sprite(services, 0x5ac, effect.transform.position, 1.0f, effect.light, spin, secondAddress);
}

// The 0x108/1, the shatter: it fades and, at life 18 with +0x8a at 1, asks for the sound 0x91 (0x5257bc).
Core::Expected<void, std::string> FadeTheShatter(ModelEffect& effect, const ModelEffectStepServices& services)
{
    effect.objectState.light =
        F32(D(effect.objectState.light) * static_cast<double>(std::bit_cast<float>(0x3f68ba2eu))); // 0x6ba26c
    if (effect.life == 18 && effect.disturbanceState == 1)
    {
        if (!services.sound)
            return Core::Unexpected(Cut("0x5257bc", "el sonido 0x91 (0x41ed10) no llegó"));
        services.sound(Audio::SoundId{0x91});
    }
    return {};
}

// 0x5257ee..0x52591a: the 0x108/2 sways and, under the ground, sometimes drops a fire 0x5db/7 and brightens.
Core::Expected<void, std::string> DropTheFlake(ModelEffect& effect, Particles::Particles& particles, float worldClock,
                                               CrtRandom& random, const ModelEffectStepServices& services)
{
    glm::vec3& position = effect.transform.position;
    if (auto swayed = SwayTheBlizzard(effect, random, 50.0f, "0x5257ee"); !swayed.HasValue())
        return swayed;
    if (auto ground = NeedTheGround(services, "0x52586c"); !ground.HasValue())
        return ground;
    // 0x525871: FCOMP and TEST AH, 1: it goes on with the height below z (or NaN).
    const double height = Ground(services, position);
    if (!(height >= D(position.z)))
    {
        if (random.Next() % 2 == 0)
        {
            if (auto made = Emit(particles, Particles::DeathSpiritFireParticle, position, effect.transform.angles,
                                 glm::vec3(1.0f), 7, effect.transform.scale, worldClock, random, "0x5258ab");
                !made.HasValue())
                return made;
        }
        return BrightenTheBlizzard(effect, random, services, "0x52591a", "0x52bfc6");
    }
    return {};
}

// 0x5256a6..0x52577a: the 0x108/0 that reaches the ground drops the frost, maybe the shard 0xca and the shatter
// 0x108/1, and dies.
Core::Expected<void, std::string> LandTheBlizzard(ModelEffect& effect, Particles::Particles& particles,
                                                  float worldClock, CrtRandom& random,
                                                  const ModelEffectStepServices& services)
{
    const glm::vec3& position = effect.transform.position;
    glm::vec3& angles = effect.transform.angles;
    if (auto ground = NeedTheGround(services, "0x5256a6"); !ground.HasValue())
        return ground;
    if (!(Ground(services, position) > D(position.z)))
        return {};
    const glm::vec3 frost{std::bit_cast<float>(0x3e75c28fu), std::bit_cast<float>(0x3e8f5c29u), 0.8f};
    const glm::vec3 point{position.x, position.y, F32(D(position.z) + 50.0)};
    const float scale = F32(static_cast<double>((random.Next() & 31) + 80) * static_cast<double>(0.025f)); // 0x6b8bd0
    if (auto made = Emit(particles, Particles::BreathParticle, point, angles, frost, Particles::StoneDustSubtype, scale,
                         worldClock, random, "0x525721");
        !made.HasValue())
        return made;
    // 0x525729: the rand() % 5 comes before 0x518cf0(0xca) (0x525750) and the 0x108/1 (0x52577a).
    const bool shard = random.Next() % 5 == 0;
    if (auto table = NeedTheEffects(services, shard ? "0x525750" : "0x52577a"); !table.HasValue())
        return table;
    if (shard)
        static_cast<void>(services.effects->CreateIceShard(point, angles, effect.light, random));
    const Kernel::ModelEffectArguments shatter{.type = BlizzardEffect,
                                               .position = point,
                                               .angles = angles,
                                               .light = effect.light,
                                               .subtype = 1,
                                               .owner = nullptr,
                                               .key = effect.disturbanceState,
                                               .byte89 = 0,
                                               .byte88 = 0,
                                               .byte1bd = 0,
                                               .scale = 0.0f};
    if (auto made = CreateBlastModelEffect(*services.effects, shatter, {}, random, {}); !made.HasValue())
        return Core::Unexpected(made.Error());
    effect.alive = false;
    return {};
}

// 0x525506..0x5259xx.
Core::Expected<void, std::string> StepTheBlizzard(ModelEffect& effect, Particles::Particles& particles,
                                                  float worldClock, CrtRandom& random,
                                                  const ModelEffectStepServices& services)
{
    const glm::vec3 white(1.0f);
    glm::vec3& position = effect.transform.position;
    glm::vec3& angles = effect.transform.angles;
    if (effect.subtype == 1)
        return FadeTheShatter(effect, services);
    if (effect.subtype == 2)
        return DropTheFlake(effect, particles, worldClock, random, services);
    if (effect.subtype != 0)
        return {};
    if (auto swayed = SwayTheBlizzard(effect, random, 10.0f, "0x52552d"); !swayed.HasValue())
        return swayed;
    if (auto made = Emit(particles, Particles::BreathParticle, position, angles, white, 0, 1.5f, worldClock, random,
                         "0x5255bb");
        !made.HasValue())
        return made;
    const bool icy = random.Next() % 2 == 0;
    if (auto made = icy ? Emit(particles, 0x5ca, position, angles, white, 1, 0.5f, worldClock, random, "0x5255fd")
                        : Emit(particles, Particles::DeathSpiritFireParticle, position, angles, white, 7,
                               effect.transform.scale, worldClock, random, "0x5255fd");
        !made.HasValue())
        return made;
    if (auto bright = BrightenTheBlizzard(effect, random, services, "0x52566c", "0x52569a"); !bright.HasValue())
        return bright;
    return LandTheBlizzard(effect, particles, worldClock, random, services);
}

// 0x52b15a..0x52b268: the /1 and /2 of the jet 0x5de, eighteen flames 0x5de/0 (the /1) or sparks 0x5dc/13 (the /2) in
// a ring of 250 around the position, randomly shifted.
Core::Expected<void, std::string> StepTheFlameRing(ModelEffect& effect, Particles::Particles& particles,
                                                   float worldClock, CrtRandom& random)
{
    constexpr int Flames = 18;
    constexpr glm::vec3 Radius{0.0f, 250.0f, 0.0f}; // 0x437a0000
    const glm::vec3 white(1.0f);
    for (int flame = 0; flame < Flames; ++flame)
    {
        const glm::vec3 turn{0.0f, 0.0f, F32(static_cast<double>(flame) * 20.0)}; // 0x6b86d0
        glm::vec3 point = Rotated(Radius, turn);
        AddTo(point, effect.transform.position);
        point.x = F32(static_cast<double>((random.Next() & 63) - 32) + D(point.x));
        point.y = F32(static_cast<double>((random.Next() & 63) - 32) + D(point.y));
        const auto made = effect.subtype == 1
                              ? Emit(particles, Particles::FlameParticle, point, effect.transform.angles, white, 0,
                                     std::bit_cast<float>(0x3f99999au), worldClock, random, "0x52b253")
                              : Emit(particles, Particles::BlueTrailFireParticle, point, effect.transform.angles, white,
                                     13, 2.5f, worldClock, random, "0x52b253");
        if (!made.HasValue())
            return made;
    }
    return {};
}

// 0x525d6c..0x525e66.
Core::Expected<void, std::string> StepTheAirForce(ModelEffect& effect)
{
    if (effect.subtype == 0)
    {
        effect.objectState.light =
            F32(D(effect.objectState.light) * static_cast<double>(std::bit_cast<float>(0x3f2aaaabu))); // 0x6b8c64
        effect.transform.scale = F32(D(effect.transform.scale) + static_cast<double>(0.2f));           // 0x6b8854
    }
    if (effect.subtype != 1)
        return {};
    effect.objectState.light = F32(static_cast<double>(effect.life) * static_cast<double>(0.1f)); // 0x6b8a34
    const glm::vec3* angles = OwnerAngles(effect);
    if (auto followed = FollowTheOwner(effect, "0x525dbf"); !followed.HasValue())
        return followed;
    if (angles == nullptr)
        return Core::Unexpected(Cut("0x525de6", "el 0x113/1 lee los ángulos de su dueño, que MuRet no tiene"));
    effect.transform.angles = *angles;
    glm::vec3 offset = Rotated({0.0f, -70.0f, 0.0f}, effect.transform.angles); // 0xc28c0000
    offset.z = F32(D(offset.z) + 100.0);                                       // 0x6b86b4
    AddTo(effect.transform.position, offset);
    return {};
}
// What the cases of the batch's step share: the local light from the step's first rand() and the services.
struct BlastStep
{
    float luminosity;
    Particles::Particles& particles;
    float worldClock;
    CrtRandom& random;
    Kernel::KalimaWater* kalima;
    const ModelEffectStepServices& services;
};

using BlastStepped = Core::Expected<Tail, std::string>;

// A case that ends with 0x52cb98's tail as it is.
BlastStepped Rotating(const Core::Expected<void, std::string>& stepped)
{
    if (!stepped.HasValue())
        return Core::Unexpected(stepped.Error());
    return Tail::Rotated;
}

BlastStepped ShieldCase(ModelEffect& effect, const BlastStep&)
{
    // 0x5210a1..0x5210e0.
    auto stepped = FollowTheOwner(effect, "0x5210a1");
    if (stepped.HasValue() && effect.life < 10)
        effect.objectState.light = F32(static_cast<double>(effect.life) * static_cast<double>(0.1f));
    return Rotating(stepped);
}

BlastStepped BlastCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheBlast(effect, step.luminosity, step.particles, step.worldClock, step.random, step.services));
}

BlastStepped WaveForceCase(ModelEffect& effect, const BlastStep& step)
{
    // 0x521316 and 0x5212b6..0x5212da.
    effect.objectState.light = F32(static_cast<double>(effect.life) * static_cast<double>(0.05f));
    return Rotating(Light(step.services, effect.transform.position, Shade(step.luminosity), 5, "0x5212da"));
}

BlastStepped InfernoCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheInferno(effect, step.luminosity, step.services));
}

BlastStepped MagicCircleCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheMagicCircle(effect, step.luminosity, step.services));
}

BlastStepped IceRockCase(ModelEffect& effect, const BlastStep& step)
{
    if (auto stepped = StepTheIceRock(effect, step.particles, step.worldClock, step.random, step.services);
        !stepped.HasValue())
        return Core::Unexpected(stepped.Error());
    return Tail::None;
}

BlastStepped ProtectionCase(ModelEffect& effect, const BlastStep&)
{
    // 0x5216ef..0x52173f.
    effect.objectState.light = std::bit_cast<float>(0x3fa66666u); // 1.3f
    if (auto stepped = FollowTheOwner(effect, "0x5216f6"); !stepped.HasValue())
        return Core::Unexpected(stepped.Error());
    effect.transform.angles.z = F32(D(effect.transform.angles.z) + 10.0); // 0x6b87a8
    const bool* alive = OwnerAlive(effect);
    const bool* seen = OwnerSeen(effect);
    if (alive == nullptr || seen == nullptr)
        return Core::Unexpected(Cut("0x52172c", "el 0xe4 lee el byte vivo y +0x16c de su dueño"));
    if (!*alive || !*seen)
        effect.alive = false;
    return Tail::Rotated;
}

BlastStepped SwordTrailCase(ModelEffect& effect, const BlastStep& step)
{
    // 0x521821..0x521861: one 0xf4 with subtype 4 − life, the same owner, +0x8a, +0x89 and +0x88.
    const ModelEffectStepServices& services = step.services;
    if (auto table = NeedTheEffects(services, "0x521861"); !table.HasValue())
        return Core::Unexpected(table.Error());
    const Kernel::ModelEffectArguments spin{.type = SpinningItemEffect,
                                            .position = effect.transform.position,
                                            .angles = effect.transform.angles,
                                            .light = effect.light,
                                            .subtype = 4 - effect.life,
                                            .owner = effect.ownerContext,
                                            .key = effect.disturbanceState,
                                            .byte89 = effect.byte89,
                                            .byte88 = effect.state,
                                            .byte1bd = 0,
                                            .scale = 0.0f};
    const BlastEffectServices record{.ownRecordDepth = services.ownRecordDepth,
                                     .ownRecordCount = services.ownRecordCount};
    const auto made = CreateBlastModelEffect(*services.effects, spin, effect.owner, step.random, record);
    if (!made.HasValue())
        return Core::Unexpected(made.Error());
    if (made.Value())
    {
        ModelEffect& item = services.effects->Effects()[*made.Value()];
        item.itemType = effect.itemType;
        item.itemLevel = effect.itemLevel;
    }
    return Tail::LifeOnly;
}

BlastStepped SpinningItemCase(ModelEffect& effect, const BlastStep& step)
{
    if (auto stepped =
            StepTheSpinningItem(effect, step.luminosity, step.particles, step.worldClock, step.random, step.services);
        !stepped.HasValue())
        return Core::Unexpected(stepped.Error());
    return Tail::LifeOnly;
}

BlastStepped BigStoneCase(ModelEffect& effect, const BlastStep&)
{
    // 0x523926..0x52396f: with the owner dead, it turns off the live byte and goes on; the position, the owner's plus
    // the start.
    const bool* alive = OwnerAlive(effect);
    const glm::vec3* owner = OwnerPosition(effect);
    if (alive == nullptr || owner == nullptr)
        return Core::Unexpected(Cut("0x52392b", "el 0xe5/5 lee el byte vivo y la posición de su dueño"));
    if (!*alive)
        effect.alive = false;
    for (int axis = 0; axis < 3; ++axis)
        effect.transform.position[axis] = F32(D((*owner)[axis]) + D(effect.start[axis]));
    return Tail::Rotated;
}

BlastStepped FallingRockCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheFallingRock(effect, step.random, step.services));
}

BlastStepped DeathStabCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(
        StepTheDeathStab(effect, step.luminosity, step.particles, step.worldClock, step.random, step.services));
}

BlastStepped PiercingTrailCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepThePiercingChild(effect, step.random, step.kalima, step.services));
}

BlastStepped GateDebrisCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheGateDebris(effect, step.particles, step.random, step.services));
}

BlastStepped BlizzardCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheBlizzard(effect, step.particles, step.worldClock, step.random, step.services));
}

BlastStepped ComboCase(ModelEffect& effect, const BlastStep&)
{
    // 0x525a66..0x525a9e.
    if (effect.subtype == 0)
    {
        if (effect.life > 4)
        {
            effect.transform.scale = F32(D(effect.transform.scale) + D(effect.turnDirection));
            effect.turnDirection = F32(D(effect.turnDirection) + static_cast<double>(0.1f));
        }
        effect.objectState.light =
            F32(D(effect.objectState.light) * static_cast<double>(std::bit_cast<float>(0x3f36db6eu))); // 0x6ba268
    }
    return Tail::Rotated;
}

BlastStepped AirForceCase(ModelEffect& effect, const BlastStep&)
{
    // 0x525d6c: without an owner, it turns off the live byte and returns without the tail.
    if (!effect.hasOwner)
    {
        effect.alive = false;
        return Tail::None;
    }
    return Rotating(StepTheAirForce(effect));
}

BlastStepped RidingSpearCase(ModelEffect&, const BlastStep&)
{
    // 0x52d1a4: the 0x10f has no case of its own; the tail moves it without turning the velocity.
    return Tail::Straight;
}

BlastStepped FlameRingCase(ModelEffect& effect, const BlastStep& step)
{
    return Rotating(StepTheFlameRing(effect, step.particles, step.worldClock, step.random));
}

template <std::int16_t Type> bool OfType(std::int16_t type)
{
    return type == Type;
}

template <std::int16_t First, std::int16_t Last> bool OfRange(std::int16_t type)
{
    return type >= First && type <= Last;
}

template <std::int16_t First, std::int16_t Second> bool OfEither(std::int16_t type)
{
    return type == First || type == Second;
}

struct BlastStepCase
{
    bool (*matches)(std::int16_t type);
    BlastStepped (*step)(ModelEffect& effect, const BlastStep& step);
};

// 0x5208a0's cases of the batch, in the order MuRet tests them; no type matches two.
constexpr std::array BlastStepCases{
    BlastStepCase{&OfType<ShieldEffect>, &ShieldCase},
    BlastStepCase{&OfType<BlastEffect>, &BlastCase},
    BlastStepCase{&OfType<WaveForceEffect>, &WaveForceCase},
    BlastStepCase{&OfType<InfernoEffect>, &InfernoCase},
    BlastStepCase{&OfType<MagicCircleEffect>, &MagicCircleCase},
    BlastStepCase{&OfRange<FirstIceRockEffect, LastIceRockEffect>, &IceRockCase},
    BlastStepCase{&OfType<ProtectionEffect>, &ProtectionCase},
    BlastStepCase{&OfType<SwordTrailEffect>, &SwordTrailCase},
    BlastStepCase{&OfType<SpinningItemEffect>, &SpinningItemCase},
    BlastStepCase{&OfEither<FirstBigStoneEffect, SecondBigStoneEffect>, &BigStoneCase},
    BlastStepCase{&OfType<FallingRockEffect>, &FallingRockCase},
    BlastStepCase{&OfType<DeathStabEffect>, &DeathStabCase},
    BlastStepCase{&OfType<PiercingTrailEffect>, &PiercingTrailCase},
    BlastStepCase{&OfEither<FirstGateDebrisEffect, SecondGateDebrisEffect>, &GateDebrisCase},
    BlastStepCase{&OfType<BlizzardEffect>, &BlizzardCase},
    BlastStepCase{&OfType<ComboEffect>, &ComboCase},
    BlastStepCase{&OfType<AirForceEffect>, &AirForceCase},
    BlastStepCase{&OfType<RidingSpearEffect>, &RidingSpearCase},
    BlastStepCase{&OfType<FlameJetEffect>, &FlameRingCase},
};
} // namespace

bool IsBlastModelEffect(std::int16_t type, std::int32_t subtype)
{
    if (type == FirstBigStoneEffect || type == SecondBigStoneEffect)
        return subtype == BigStoneOwnerSubtype;
    if (type == PiercingTrailEffect)
        return subtype == PiercingChildSubtype;
    if (type == FlameJetEffect)
        return subtype == 1 || subtype == 2;
    return type == ProtectionEffect || (type >= FirstIceRockEffect && type <= LastIceRockEffect) ||
           type == MagicCircleEffect || (type >= FallingRockEffect && type <= InfernoEffect) ||
           (type >= DeathStabEffect && type <= ShieldEffect) || type == FirstGateDebrisEffect ||
           type == SecondGateDebrisEffect || type == RidingSpearEffect || type == ComboEffect || type == AirForceEffect;
}

bool StepsAsBlastModelEffect(const ModelEffect& effect)
{
    return IsBlastModelEffect(effect.type, effect.subtype);
}

Core::Expected<std::optional<std::size_t>, std::string>
CreateBlastModelEffect(ModelEffects& effects, const Kernel::ModelEffectArguments& arguments,
                       const ModelEffectOwner& owner, CrtRandom& random, const BlastEffectServices& services)
{
    if (!IsBlastModelEffect(arguments.type, arguments.subtype))
        return Core::Unexpected(Cut("0x518e3c", std::format("el alta del efecto {:#x}/{} no es de este lote",
                                                            arguments.type, arguments.subtype)));
    const auto slot = effects.Begin(arguments);
    if (!slot)
        return std::optional<std::size_t>{};
    ModelEffect& effect = effects.Effects()[*slot];
    effect.owner = owner;
    if (auto begun = BeginTheCase(effects, effect, arguments, random, services); !begun.HasValue())
        return Core::Unexpected(begun.Error());
    return slot;
}

Core::Expected<void, std::string> StepBlastModelEffect(ModelEffect& effect, const Models::Skeleton* skeleton,
                                                       Particles::Particles& particles, float worldClock,
                                                       CrtRandom& random, int lightDraw, Kernel::KalimaWater* kalima,
                                                       const ModelEffectStepServices& services)
{
    const glm::vec3 before = effect.transform.position;
    const auto found = std::ranges::find_if(BlastStepCases, [&effect](const BlastStepCase& stepCase)
                                            { return stepCase.matches(effect.type); });
    if (found == BlastStepCases.end())
        return Core::Unexpected(Cut(
            "0x5208a0", std::format("el paso del efecto {:#x}/{} no es de este lote", effect.type, effect.subtype)));
    const BlastStep step{StepLuminosity(lightDraw, effect.life), particles, worldClock, random, kalima, services};
    const BlastStepped tail = found->step(effect, step);
    if (!tail.HasValue())
        return Core::Unexpected(tail.Error());
    FinishTheStep(effect, skeleton, services, tail.Value(), before);
    return {};
}
} // namespace Client::Effects
