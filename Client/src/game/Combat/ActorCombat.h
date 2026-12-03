#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Tables/ItemTable.h"
#include "Sound/MonsterSounds.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Models
{
class IModelLibrary;
struct Skeleton;
} // namespace Client::Models
namespace Client::Kernel
{
class WorldState;
struct ActorState;
} // namespace Client::Kernel

namespace Client::Assets
{
class FaunaModels;
} // namespace Client::Assets

namespace Client::Terrain
{
struct TerrainLighting;
struct WorldTerrain;
} // namespace Client::Terrain

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Tables
{
struct MonsterSkillTable;
} // namespace Client::Tables

namespace Client::Combat
{

// A model's sound table (ModelSounds, from 0x612c80), for the tests: without it, WorldRuntime::modelSounds, which each
// monster's creation writes (0x612d90 from 0x5141e0, MonsterSounds.h).
using ModelSoundLookup = std::function<std::optional<Sound::ModelSounds>(std::uint16_t model)>;

// What 0x4f4a10 and 0x4f5660 read: the world (the hero of 0x743a170, the own record, the map and the last requested
// sound), the CRT's rand(), the skeletons for 0x4ea030 (Player.bmd apart, as MoveHero has it) and Item.bmd for the
// weapon's +0x1e mark.
struct ActorCombatContext
{
    Kernel::WorldState& world;
    // MonsterSkill.bmd (0x7437670), which 0x4f92f0 reads.
    const Tables::MonsterSkillTable& monsterSkills;
    Crt::CrtRandom& random;
    const Models::Skeleton* playerSkeleton = nullptr;
    const Models::IModelLibrary* models = nullptr;
    const Tables::ItemTable* items = nullptr;
    // Empty: WorldRuntime::modelSounds. Without either, the ten zero WORDs of 0x60dc80 (SoundsOrZeros): 0x4f4a10 draws
    // its rand() and requests 0xd2 (08, P-C253).
    ModelSoundLookup modelSounds{};
    // The current map's terrain (Terrain::TerrainState::current), whose TerrainWall the deaths and the effects read;
    // without it, an empty one, and they stop where they read it.
    const Terrain::WorldTerrain* terrain = nullptr;
    // The dynamic light (Terrain::TerrainState::dynamicLight) the effects add to; nullptr: adding one stops.
    Terrain::TerrainLighting* dynamicLighting = nullptr;
    // The models a creation loads (Assets::AssetsState::fauna). nullptr: readers find no model, writers stop.
    Assets::FaunaModels* faunaModels = nullptr;
};
[[nodiscard]] GAME_API ActorCombatContext CombatContextOf(const Kernel::WorldEntryResources& resources);

// The skeleton whose actions 0x4ea030 gives the character, by its model (+2): Player.bmd apart for the players,
// otherwise the fauna's or the library's; nullptr without one.
[[nodiscard]] GAME_API const Models::Skeleton* ActorSkeletonOf(const Kernel::ActorState& actor,
                                                               const ActorCombatContext& context);

// 0x4f4a10, SetPlayerAttack: the strike action by the model, the weapons and the mount, the sound with the frame at 0
// (in WorldRuntime::lastSoundId) and +0x38f + 1. Called by the hero's attack on arrival (0x5650c0) and the 0x18's
// actions 0x78/0x79 (0x4cb750). It cuts, with its address, at what belongs to another wave or milestone.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SetActorAttack(Kernel::ActorState& actor,
                                                                        const ActorCombatContext& context);

// SetActorAttack with the context of `resources` (CombatContextOf): the strike of the 0x18 (Actors::AttackStarter).
[[nodiscard]] GAME_API Core::Expected<void, std::string> StartTheAttack(Kernel::ActorState& actor,
                                                                        const Kernel::WorldEntryResources& resources);

// 0x4f5660, SetPlayerDie: the own life at 0 for the hero, the death action (0xc3 or 6) and, with the frame at 0, the
// sound (lastSoundId) and the frame at 0.001.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SetActorDie(Kernel::ActorState& actor,
                                                                     const ActorCombatContext& context);
} // namespace Client::Combat
