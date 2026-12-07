#include "MapScripts/Kalima/KalimaObjectStep.h"

#include "Core/Expected.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Fauna/FaunaState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldMap.h"
#include "Kernel/SceneId.h"
#include "Particles/Particles.h"
#include "Effects/ModelEffects.h"
#include "Particles/ParticleOwner.h"
#include "Audio/SoundId.h"
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::MapScripts::Kalima
{
namespace
{
constexpr Audio::SoundId AmbientSound{0x1d3};
constexpr std::int32_t PeriodicSound = 0x1d4;
constexpr std::int32_t RegionSound = 0x1d9;
constexpr int AmbientPeriod = 100;
constexpr int RegionPeriod = 50;
constexpr int SoundAlternatives = 2;
constexpr int SelectorGate = 10;
constexpr int ParticleGate = 5;
constexpr int ParticleSpread = 800;

void PlayKalimaSound(Kernel::WorldState& world, Audio::SoundId sound)
{
    world.Fauna().Sound(sound.Value(), nullptr);
    world.RequestSound(sound);
}

void RegionSoundOf(Kernel::WorldState& world, Models::ClothWorld& cloth)
{
    Kernel::ActorState& hero = world.Hero();
    const auto x = [&]
    {
        const Models::LogicalAccess access(hero.cellXAccesses, cloth.random, Models::SmallLogicalCloseRandoms,
                                           hero.cellXLeft);
        return static_cast<std::int32_t>(hero.cellX);
    }();
    const auto y = [&]
    {
        const Models::LogicalAccess access(hero.cellYAccesses, cloth.random, Models::SmallLogicalCloseRandoms,
                                           hero.cellYLeft);
        return static_cast<std::int32_t>(hero.cellY);
    }();
    constexpr std::int32_t MinX = 25, MaxX = 51, MinY = 44, MaxY = 119;
    if (x >= MinX && x <= MaxX && y >= MinY && y <= MaxY &&
        Models::ReadTheStepCounterRaw(cloth) % RegionPeriod == 0) // 0x43880d
        PlayKalimaSound(world, Audio::SoundId{RegionSound + cloth.random.Next() % SoundAlternatives});
}

void OwnRecordSound(Kernel::WorldState& world, Models::ClothWorld& cloth)
{
    const Models::LogicalAccess access(world.OwnRecordDepth(), cloth.random, Models::OwnRecordCloseRandoms);
    constexpr std::uint8_t LastLevel = 7;
    const auto& hero = world.Hero();
    if (KalimaLevelOf(hero.characterClass, world.OwnCharacter().level) == LastLevel)
        RegionSoundOf(world, cloth);
}
} // namespace

std::uint8_t KalimaLevelOf(std::uint8_t characterClass, std::uint16_t level)
{
    // 0x6b8b18..0x6b8b80: the seven upper bounds are 999, even where they overlap.
    // The first range that accepts returns its ordinal; with none, 0x4379dd returns 7.
    constexpr std::array<std::uint16_t, 14> Lower{40, 131, 181, 231, 281, 331, 350, 20, 111, 161, 211, 261, 311, 350};
    constexpr std::uint16_t Upper = 999;
    constexpr std::uint8_t ClassMask = 7;
    constexpr std::uint8_t LevelsPerGroup = 7;
    const auto base = static_cast<std::size_t>(
        (characterClass & ClassMask) == 3 || (characterClass & ClassMask) == 4 ? LevelsPerGroup : 0);
    for (std::uint8_t index = 0; index < LevelsPerGroup; ++index)
        if (level >= Lower[base + index] && level <= Upper)
            return static_cast<std::uint8_t>(index + 1);
    return LevelsPerGroup;
}

Core::Expected<std::int32_t, std::string> StepKalimaObjectPrelude(Kernel::WorldState& world, Models::ClothWorld& cloth)
{
    PlayKalimaSound(world, AmbientSound);
    if (Models::ReadTheStepCounterRaw(cloth) % AmbientPeriod == 0) // 0x4385d0
        PlayKalimaSound(world, Audio::SoundId{PeriodicSound + cloth.random.Next() % SoundAlternatives});
    OwnRecordSound(world, cloth);
    // 0x438904: its own close before the gate. The count is read only if the gate accepts.
    if (cloth.random.Next() % SelectorGate == 0 && world.ObjectSelectionCount() != 0)
        return cloth.random.Next() % world.ObjectSelectionCount();
    if (cloth.random.Next() % ParticleGate != 0)
        return std::int32_t{0};
    // 0x438947..0x4389ca: both draws come before the creator, even with a full pool.
    const Kernel::ActorState& hero = world.Hero();
    constexpr double SpreadCenter = 400, ParticleHeight = 50, EffectHeight = 800;
    constexpr int EffectGate = 15;
    const glm::vec3 light{0.3f, 0.8f, 1};
    glm::vec3 position;
    position.x = static_cast<float>((static_cast<double>(cloth.random.Next() % ParticleSpread) + hero.position.x) -
                                    SpreadCenter);
    position.y = static_cast<float>((static_cast<double>(cloth.random.Next() % ParticleSpread) + hero.position.y) -
                                    SpreadCenter);
    position.z = static_cast<float>(static_cast<double>(hero.position.z) + ParticleHeight);
    const auto created = world.Particles().CreateKalimaChecked(
        {0x5ac, position, hero.angles, light, 7, 1.0f}, 0.0f, cloth.random,
        static_cast<std::int32_t>(Kernel::SceneId::Game), {Particles::ParticleOwnerKind::Actor, world.HeroIndex()});
    if (!created.HasValue())
        return Core::Unexpected(std::string("0x4389ca: falló el alta5ac/7 del héroe"));
    if (cloth.random.Next() % EffectGate == 0)
    {
        position.z = static_cast<float>(static_cast<double>(hero.position.z) + EffectHeight);
        static_cast<void>(world.Map().effects.CreateKalimaEffect(position, glm::vec3(0), light, cloth.random));
        constexpr Audio::SoundId EffectSound{0x1d7};
        PlayKalimaSound(world, EffectSound);
    }
    return std::int32_t{0};
}
} // namespace Client::MapScripts::Kalima
