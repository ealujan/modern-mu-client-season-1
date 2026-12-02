#include "Pets/PetStats.h"

#include "Crt/CrtRandom.h"
#include "Pets/PetWindowState.h"
#include "Models/LogicalAccess.h"
#include "Pets/DarkSpirit.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Player/OwnDerivedStats.h"
#include "Items/OwnItemPlacement.h"
#include "Player/OwnStatHelpers.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Client::Pets
{
namespace
{
// The equipment slots of +0xbce (the raven's durability, 0x418170) and of +0xdac (the horse, 0x42214a).
constexpr std::size_t RavenEquipmentSlot = 1;

// 0x4222fd and 0x418207, in 32 bits.
std::uint32_t NextExperience(std::uint32_t level)
{
    const std::uint32_t next = level + 1;
    return (level + 11) * next * next * next * 100;
}

// +0x36 + +0x20 of the own record, opened and closed around the read.
std::uint32_t Allowance(Kernel::WorldState& world, Crt::CrtRandom& random)
{
    const Models::LogicalAccess access(world.Runtime().ownRecordDepth, random, Models::OwnRecordCloseRandoms);
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    return static_cast<std::uint32_t>(own.word36) + own.leadership;
}

} // namespace

std::uint8_t OwnDurability(Kernel::WorldState& world, Crt::CrtRandom& random, std::size_t slot)
{
    const Models::LogicalAccess access(world.Runtime().ownRecordDepth, random, Models::OwnRecordCloseRandoms);
    return world.OwnCharacter().equipment[slot].durability;
}

void ResetThePets(Kernel::WorldRuntime& runtime)
{
    runtime.petWindow.tab = 0;
    runtime.panels.delegated.pet = 0;
    runtime.pets = {};
}

void UpdatePetStats(std::uint8_t pet, Kernel::WorldState& world, Crt::CrtRandom& random)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    UpdatePetStats(pet, world, runtime.pets, runtime.ownRecordDepth, random);
}

void UpdatePetStats(std::uint8_t pet, const Kernel::WorldState& world,
                    std::array<Kernel::PetStats, Kernel::PetStatsCount>& pets, std::uint8_t& ownRecordDepth,
                    Crt::CrtRandom& random)
{
    std::uint32_t allowance = 0;
    std::uint32_t strength = 0;
    std::uint32_t word2a = 0;
    {
        const Models::LogicalAccess access(ownRecordDepth, random, Models::OwnRecordCloseRandoms);
        const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        strength = own.strength;
        allowance = static_cast<std::uint32_t>(own.word36) + own.leadership;
        word2a = own.word2a;
    }
    if (pet != Kernel::RavenPetStats && pet != Kernel::DarkHorsePetStats)
        return;
    Kernel::PetStats& stats = pets[pet];
    const std::uint32_t level = stats.level;
    stats.nextExperience = NextExperience(level);
    if (pet == Kernel::RavenPetStats)
    {
        // 0x42226a..0x4222c3: the raven's, like those of 0x417f30.
        stats.word0c = static_cast<std::uint16_t>((level + 12) * 15 + (allowance >> 3));
        stats.word0e = static_cast<std::uint16_t>((allowance >> 2) + 200 + level * 15);
    }
    else
    {
        // 0x4222f0..0x422381: the horse, with strength and +0x2a; +0xe is +0xc and a half, in 16 bits.
        const auto word0c = static_cast<std::uint16_t>(allowance / 10 + (word2a + strength) / 10 + level * 5);
        stats.word0c = word0c;
        stats.word0e = static_cast<std::uint16_t>((word0c >> 1) + word0c);
    }
    stats.word10 = static_cast<std::uint16_t>(allowance / 50 + (level << 2) / 5 + 20);
    stats.word12 = static_cast<std::uint16_t>(level * 16 + 1000);
}

void ApplyRavenInfo(Kernel::DarkSpirit& raven, std::uint8_t level, std::uint32_t experience, Kernel::WorldState& world,
                    Crt::CrtRandom& random)
{
    const std::uint32_t allowance = Allowance(world, random);
    raven.word1e2 = level;
    raven.level = level;
    raven.durability = OwnDurability(world, random, RavenEquipmentSlot);
    raven.experience = experience;
    raven.nextExperience = NextExperience(level);
    const std::uint32_t current = raven.level;
    raven.word456 = static_cast<std::uint16_t>((allowance >> 2) + 200 + current * 15);
    raven.word454 = static_cast<std::uint16_t>((current * 3 + 0x24) * 5 + (allowance >> 3));
    raven.word458 = static_cast<std::uint16_t>(20 + allowance / 50 + (current << 2) / 5);
    raven.word45a = static_cast<std::uint16_t>(current * 16 + 1000);
}

} // namespace Client::Pets
