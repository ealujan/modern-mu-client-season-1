#include "Pets/In/PetOrders.h"
#include "Kernel/ActorSearch.h"

#include "Crt/CrtRandom.h"
#include "Protocol/Pets/PetOrders.h"
#include "Kernel/ActorState.h"
#include "Pets/DarkSpirit.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Audio/SoundId.h"
#include "Models/Cloth.h"

#include <cstddef>
#include <cstdint>

namespace Client::Pets::In
{
namespace
{
constexpr std::uint8_t ChargingState = 5;
constexpr std::uint8_t ShoutingState = 6;

// 0x4164f0(state); the far count is +0x6c.
void SetRavenState(DarkSpirit& spirit, std::uint8_t state)
{
    spirit.far = 0;
    spirit.state = state;
}
} // namespace

void ApplyPetOrder(const Protocol::Pets::PetOrder& order, Kernel::WorldState& world)
{
    Kernel::ActorState& hero = world.Hero();
    if (!hero.darkSpirit)
        return;
    DarkSpirit& spirit = *hero.darkSpirit;
    spirit.order = order.order;
    if (spirit.state != ChargingState && spirit.state != ShoutingState)
        spirit.byte1ad = 0;
    if (order.order != Protocol::Pets::FollowTargetOrder)
        return;
    // 0x41653d..0x41655e: the target is the key's character, present or not.
    spirit.byte1ad = 1;
    spirit.target = Kernel::ActorWithKey(world, order.key);
}

void ApplyPetAttack(const Protocol::Pets::PetAttack& attack, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::ActorState& owner = world.Actors()[Kernel::ActorWithKey(world, attack.owner)];
    if (!owner.darkSpirit)
        return;
    DarkSpirit& spirit = *owner.darkSpirit;
    const std::size_t target = Kernel::ActorWithKey(world, attack.target);
    spirit.target = target;
    constexpr std::uint32_t Stopped = 0x1000;
    constexpr std::uint32_t Hidden = 0x4000;
    if ((owner.flags78 & Stopped) == Stopped)
        return;
    spirit.target3b0 = static_cast<std::uint16_t>(target);
    const auto state = static_cast<std::uint8_t>(attack.kind + 5);
    if ((owner.flags78 & Hidden) == Hidden)
    {
        SetRavenState(spirit, state);
        return;
    }
    spirit.byte38d = 0;
    SetRavenState(spirit, state);
    if (spirit.state == ChargingState)
    {
        spirit.byte1ad = 1;
        // 0x4165ff..0x41662b: rand() % 10 by CDQ/IDIV, FILD and FADD 20 (0x6b86d0).
        const int roll = resources.cloth.random.Next() % 10;
        spirit.floatF0 = 0.5f;
        spirit.speed = static_cast<float>(roll) + 20.0f;
        world.Runtime().RequestSound(Audio::SoundId{0x1d2});
        return;
    }
    if (spirit.state == ShoutingState)
        world.Runtime().RequestSound(Audio::SoundId{0x1d0});
}
} // namespace Client::Pets::In
