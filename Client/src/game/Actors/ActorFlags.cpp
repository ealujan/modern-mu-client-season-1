#include "Actors/ActorFlags.h"

#include "Kernel/EffectSpawner.h"
#include "Core/Expected.h"
#include "Tables/PlayerModels.h"
#include "Kernel/ActorState.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WorldState.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Actors
{
namespace
{
constexpr std::int32_t AnySubtype = -1;
// The effects and joints that go away with the flags (0x4e6910).
constexpr std::int16_t ShieldEffect = 0x5ac;
constexpr std::int16_t SwordEffect = 0x628;
constexpr std::int32_t FlameJoint = 0x10f;
// 0x4e6c3d..0x4e6c4d: the types that keep 0x10000 in +0x7c instead of +0x78.
constexpr std::uint16_t FirstOtherFlagsType = 0x204;
constexpr std::uint16_t LastOtherFlagsType = 0x208;

// The shape of almost every case: if the bit is set, it subtracts it.
void Lower(std::uint32_t& flags, std::uint32_t bit)
{
    if ((flags & bit) == bit)
        flags -= bit;
}

Core::Expected<void, std::string> NoEffectHooks(std::uint32_t mask)
{
    return Core::Unexpected(std::format("0x4e6910: no effect hooks to turn off the effects of flag {:#x}", mask));
}

void KillTheFlames(Kernel::ActorState& actor, Kernel::WorldState& world)
{
    KillJointsOf(world.DrawTail().joints, FlameJoint, &actor, 4);
    KillJointsOf(world.DrawTail().joints, FlameJoint, &actor, 9);
}

// 0x4e6950..0x4e6a06 and 0x4e6a8c..0x4e6b07: the flags of +0x78 that take only themselves.
constexpr std::array<std::uint32_t, 11> OnlyTheFlag{0x1,   0x2,    0x4,    0x20,   0x80,     0x200,
                                                    0x800, 0x2000, 0x4000, 0x8000, 0x1000000};

// The flags of +0x78 whose effect goes away with them.
struct FlagEffect
{
    std::uint32_t mask = 0;
    std::int16_t type = 0;
    std::int32_t subtype = 0;
};
constexpr std::array<FlagEffect, 4> FlagEffects{{{.mask = 0x10, .type = ShieldEffect, .subtype = 1},
                                                 {.mask = 0x40, .type = SwordEffect, .subtype = 0},
                                                 {.mask = 0x400, .type = ShieldEffect, .subtype = 2},
                                                 {.mask = 0x1000, .type = SwordEffect, .subtype = 5}}};

Core::Expected<void, std::string> LowerWithItsEffect(const FlagEffect& flag, Kernel::ActorState& actor,
                                                     Kernel::WorldState& world, const Kernel::IEffectSpawner* spawner)
{
    Lower(actor.flags78, flag.mask);
    if (spawner == nullptr)
        return NoEffectHooks(flag.mask);
    static_cast<void>(spawner->KillTheEffectsOf(world.Map().effects, flag.type, &actor, flag.subtype));
    return {};
}

// 0x4e6cb6..0x4e6e4c: the 0x100000 of +0x7c and thirteen of +0x78, in this order, and then the effects and joints.
Core::Expected<void, std::string> LowerTheFlag100000(Kernel::ActorState& actor, Kernel::WorldState& world,
                                                     const Kernel::IEffectSpawner* spawner)
{
    constexpr std::uint32_t Mask = 0x100000;
    Lower(actor.flags7c, Mask);
    for (const std::uint32_t bit :
         {0x1u, 0x2u, 0x4u, 0x8u, 0x400u, 0x10u, 0x20u, 0x40u, 0x100u, 0x800u, 0x1000u, 0x4000u, 0x200u})
        Lower(actor.flags78, bit);
    if (spawner == nullptr)
        return NoEffectHooks(Mask);
    auto& effects = world.Map().effects;
    static_cast<void>(spawner->KillTheEffectsOf(effects, ShieldEffect, &actor, 2));
    static_cast<void>(spawner->KillTheEffectsOf(effects, ShieldEffect, &actor, 1));
    static_cast<void>(spawner->KillTheEffectsOf(effects, SwordEffect, &actor, 0));
    KillTheFlames(actor, world);
    KillJointsOf(world.DrawTail().joints, FlameJoint, &actor, 0);
    return {};
}
} // namespace

void KillJointsOf(std::span<Kernel::JointState> joints, std::int32_t type, const void* owner, std::int32_t subtype)
{
    for (Kernel::JointState& joint : joints)
    {
        if (!joint.alive || joint.type != type || joint.ownerContext != owner)
            continue;
        if (subtype != AnySubtype && joint.subtype != subtype)
            continue;
        joint.alive = false;
    }
}

Core::Expected<void, std::string> RemoveActorFlag(std::uint32_t mask, Kernel::ActorState& actor,
                                                  Kernel::WorldState& world, const Kernel::IEffectSpawner* spawner)
{
    if (std::ranges::find(OnlyTheFlag, mask) != OnlyTheFlag.end())
    {
        Lower(actor.flags78, mask);
        return {};
    }
    switch (mask)
    {
    // 0x4e69a5 and 0x4e6ede: 8 (and 0x2000000 like it), and the joints 0x10f/4 and 0x10f/9 even if it was not set.
    case 0x8:
    case 0x2000000:
        Lower(actor.flags78, mask);
        KillTheFlames(actor, world);
        return {};
    case 0x10:
    case 0x40:
    case 0x400:
    case 0x1000:
        return LowerWithItsEffect(*std::ranges::find(FlagEffects, mask, &FlagEffect::mask), actor, world, spawner);
    // 0x4e6a4f: the joint 0x10f/0 only on a player.
    case 0x100:
        Lower(actor.flags78, mask);
        if (actor.type == Tables::PlayerSkeletonModel)
            KillJointsOf(world.DrawTail().joints, FlameJoint, &actor, 0);
        return {};
    // 0x4e6c23: with the bit in +0x78, types 0x204 to 0x208 subtract it from +0x7c, whether they have it or not
    // (wraps).
    case 0x10000:
        if ((actor.flags78 & mask) != mask)
            return {};
        if (actor.type >= FirstOtherFlagsType && actor.type <= LastOtherFlagsType)
            actor.flags7c -= mask;
        else
            actor.flags78 -= mask;
        return {};
    case 0x20000:
    case 0x40000:
    case 0x80000:
        Lower(actor.flags7c, mask);
        return {};
    case 0x100000:
        return LowerTheFlag100000(actor, world, spawner);
    // 0x4e6ea5: the one in +0x7c and, then, 0x20000.
    case 0x10000000:
        Lower(actor.flags7c, mask);
        Lower(actor.flags7c, 0x20000);
        return {};
    default:
        return {};
    }
}

void SettleMonsterFlags(Kernel::ActorState& actor)
{
    constexpr std::uint32_t Stunned = 0x100;
    constexpr std::uint32_t Frozen = 0x8;
    if (actor.type == Tables::PlayerSkeletonModel)
        return;
    if ((actor.flags78 & Stunned) == Stunned)
    {
        actor.flags78 -= Stunned;
        actor.byte110 = 0x21;
    }
    else if ((actor.flags78 & Frozen) == Frozen)
    {
        actor.flags78 -= Frozen;
        actor.byte110 = 0x22;
    }
}
} // namespace Client::Actors
