#include "Session/WorldEntry.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Items/ItemsState.h"
#include "Movement/GameMovementState.h"
#include "Tables/PlayerModels.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Maps/MapId.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Models/IModelLibrary.h"
#include "Models/LogicalAccess.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorConstruction.h"
#include "Actors/ActorEquipment.h"
#include "Combat/CombatActionSpeeds.h"
#include "Kernel/ActorState.h"
#include "Ui/PanelRegistry.h"
#include "Session/IWorldEntryPublisher.h"
#include "Hud/MapBanner.h"
#include "Session/MapLoad.h"
#include "Session/ModuleStates.h"
#include "Session/SessionGlobals.h"
#include "Player/OwnStatHelpers.h"
#include "Kernel/SceneId.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/WorldMap.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Session/WorldTransitionSupport.h"
#include "Camera/GameCamera.h"
#include "Effects/ModelEffects.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/WorldTerrain.h"
#include "Terrain/TerrainState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace Client::Session
{
namespace
{
// 0x4c44b3: the hero comes from the pool's first 400 records.
constexpr int HeroSlots = 400;
// 0x4c44c2..0x4c44d1: (direction − 1) · 45, with 0x6b87d4 (1) and 0x6b8848 (45).
constexpr double DirectionOffset = 1.0;
constexpr double DegreesPerDirection = 45.0;
// 0x4c48eb: the waiting counter at 30.
constexpr std::int32_t EntryWait = Movement::WaitDrawThreshold;
// 0x4c49d6..0x4c4a11: the sounds outside Blood Castle (11 to 17) and Chaos Castle (18 to 23).
using Maps::FirstBloodCastleMap;
using Maps::FirstChaosCastleMap;
using Maps::LastBloodCastleMap;
using Maps::LastChaosCastleMap;
constexpr Audio::SoundId OutsideBloodCastleSound = Sound::BloodCastleSound;
constexpr Audio::SoundId FirstOutsideChaosCastleSound = Sound::ChaosCastleSound;
constexpr Audio::SoundId SecondOutsideChaosCastleSound = Sound::ChaosSound;

Kernel::ActorState& HeroOf(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    return world.Actors()[static_cast<std::size_t>(world.HeroSlot())];
}

Actors::ActorStopContext StopContextOf(const Kernel::WorldEntryResources& resources, const Models::Skeleton& player)
{
    return Actors::ActorStopContext{.world = resources.world,
                                    .map = resources.world.CurrentMap(),
                                    .scene = Kernel::SceneId::Game,
                                    .playerSkeleton = player,
                                    .items = resources.items,
                                    .random = resources.cloth.random,
                                    .terrainWalls = Kernel::TerrainOf(resources).attributes
                                                        ? &Kernel::TerrainOf(resources).attributes->cells
                                                        : nullptr};
}

// 0x4c40cb..0x4c41c4: opens its own registry, copies the stats and closes it (the first inline close).
void ApplyTheStats(const Protocol::FrontEnd::CharacterSelectResult& reply, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    const Models::LogicalAccess access(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
    world.OwnCharacter().ApplyStats(reply, resources.log);
}

// 0x4c41cf..0x4c44a8: the current world, 0x61a560, the C1 04 BD 00 on map 34 (0x4c41e1) and 0x447d70. The reply
// arrives in scene 5.
Core::Expected<void, std::string> LoadTheWorld(std::uint8_t map, std::uint16_t playerKey,
                                               const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    world.CurrentMap() = Maps::MapId{map};
    if (resources.states == nullptr)
    {
        return Core::Unexpected(std::string("0x61a560: no hay estado del terreno para la carga"));
    }
    Terrain::TerrainState& terrain = resources.states->terrain;
    const auto loaded = LoadMap(map, MapLoadContext{.dataRoot = resources.dataRoot,
                                                    .world = world,
                                                    .terrain = terrain,
                                                    .scene = Kernel::SceneId::Game,
                                                    .playerKey = playerKey,
                                                    .random = resources.cloth.random,
                                                    .requestCastleSiegeState = resources.requestCastleSiegeState,
                                                    .faunaModels = &resources.states->assets.fauna,
                                                    .objectModels = resources.states->assets.objectModels});
    if (!loaded.HasValue())
    {
        return loaded;
    }
    if (world.CurrentMap() == Maps::CrywolfMap && resources.requestCrywolfState)
    {
        resources.requestCrywolfState();
    }
    resources.selection.BorrowTerrain(world.CurrentMap(), &terrain.current);
    resources.cameraInput.map = static_cast<std::uint8_t>(world.CurrentMap());
    ArmEventMapObject(world.CurrentMap(), world);
    return {};
}

// 0x4c44ad..0x4c4516: the hero's slot, its construction and the player's key. A second reply draws another slot without
// looking at the previous hero's, which has the same key and survives 0x510f70 in its own (Q-C196); if it lands on the
// same one, 0x511290 rebuilds it there.
Core::Expected<void, std::string> BuildTheHero(const Protocol::FrontEnd::CharacterSelectResult& reply,
                                               std::uint16_t playerKey, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    world.HeroSlot() = resources.cloth.random.Next() % HeroSlots;
    const auto angle =
        static_cast<float>((static_cast<double>(reply.direction) - DirectionOffset) * DegreesPerDirection);
    Kernel::ActorState& hero = HeroOf(resources);
    const Actors::ActorConstructionContext construction{.terrain = Kernel::TerrainOf(resources),
                                                        .map = world.CurrentMap(),
                                                        .scene = Terrain::CullingScene::Game,
                                                        .fixedHeight = resources.camera.fixedHeight};
    const auto built = Actors::ConstructActor(hero, Tables::PlayerSkeletonModel, {reply.x, reply.y, angle},
                                              construction, resources.cloth);
    if (!built.HasValue())
    {
        return built;
    }
    hero.key = playerKey;
    return {};
}

// 0x4c4522..0x4c470b: the class from its own registry and the skin at 0 (the second inline close), then the PK, the
// CtlCode and +0x88.
void CopyTheIdentity(const Protocol::FrontEnd::CharacterSelectResult& reply,
                     const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::ActorState& hero = HeroOf(resources);
    {
        const Models::LogicalAccess access(world.OwnRecordDepth(), resources.cloth.random,
                                           Models::OwnRecordCloseRandoms);
        hero.characterClass = world.OwnCharacter().characterClass;
        hero.skin = 0;
    }
    hero.pk = reply.pk;
    hero.controlCode = reply.controlCode;
    hero.kind = 1;
}

// 0x4c4712: 0x512a30 with the previously published hero (0x743a170 changes only at 0x4c4725): WinMain's slot 0 on the
// first reply and the previous hero on a second. 0x550d10 sets that one's +0x358 (0x40d010, Q-C197). If the hero's slot
// is the published one's, 0x505820 runs there; if not, 0x550990 reads what the last character drawing left: the
// selection's or the last player the game drew (Q-C188).
Core::Expected<void, std::string> DressTheHero(const Kernel::WorldEntryResources& resources,
                                               const Models::Skeleton& player, WorldEntryResult& result)
{
    Kernel::WorldState& world = resources.world;
    const Actors::ActorEquipmentContext equipment{.own = world.OwnCharacter(),
                                                  .ownRecordAccesses = world.OwnRecordDepth(),
                                                  .publishedHero = world.Hero(),
                                                  .fullSetScan = world.FullSetScan(),
                                                  .stop = StopContextOf(resources, player),
                                                  .itemSetTables = resources.itemSetTables,
                                                  .itemSets = &world.ItemSets(),
                                                  .held = Player::HeldItemOf(world.Cursor())};
    const auto dressed = Actors::ApplyActorEquipment(HeroOf(resources), equipment);
    if (!dressed.HasValue())
    {
        return Core::Unexpected(dressed.Error());
    }
    if (dressed.Value().sound)
    {
        result.sounds.push_back(*dressed.Value().sound);
    }
    return {};
}

// 0x4c4725..0x4c481e: the published hero, for the camera too; the name and the emptied equipment, with the third inline
// close.
void PublishTheHero(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    world.SetHero(static_cast<std::size_t>(world.HeroSlot()));
    Kernel::ActorState& hero = HeroOf(resources);
    resources.cameraInput.hero = hero.position;
    if (const auto& attributes = Kernel::TerrainOf(resources).attributes)
    {
        const std::size_t cell = Data::Terrain::CellIndex(hero.cellX, hero.cellY);
        resources.cameraInput.cellAttribute = static_cast<std::uint8_t>(attributes->cells[cell]);
    }
    const Models::LogicalAccess access(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
    Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    std::copy_n(own.name.begin(), hero.name.size(), hero.name.begin());
    own.ClearEquipmentForEntry();
}

// 0x4c4823..0x4c484b and 0x4c4959..0x4c4971: 0x518cf0(0x61f, position, angles, light, 0, hero, −1, …). With the table
// full it creates nothing, like the original.
void CreateTheArrival(const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState& hero = HeroOf(resources);
    static_cast<void>(resources.world.Map().effects.Create({.type = Effects::ArrivalEffect,
                                                            .position = hero.position,
                                                            .angles = hero.angles,
                                                            .light = hero.light,
                                                            .owner = &hero,
                                                            .key = 0xffff}));
}

// 0x4c486d..0x4c4935: opens the counter, sets it to 30 and closes it (0x412890).
void StartTheWait(const Kernel::WorldEntryResources& resources)
{
    Session::RuntimeStates& runtime = resources.world.States();
    const Models::LogicalAccess access(runtime.movement.warpDepth, resources.cloth.random,
                                       Models::SmallLogicalCloseRandoms);
    runtime.movement.warpCounter = EntryWait;
}

// 0x4c4987: 0x657a90 closes the open panels and the panels' dialog; with all closed, the 2 rand() of the trade and NPC
// shop queries.
Core::Expected<void, std::string> CloseTheWindows(const Kernel::WorldEntryResources& resources)
{
    Ui::PanelRegistry panels(resources.world, resources.cloth.random);
    return panels.CloseAll();
}

// 0x4c49e7..0x4c4a16: stop the tracks with rewind outside the event maps.
void AskForTheSounds(Maps::MapId map, Kernel::WorldState& world, WorldEntryResult& result)
{
    if (map < FirstBloodCastleMap || map > LastBloodCastleMap)
    {
        world.StopSound(OutsideBloodCastleSound, true);
        result.sounds.push_back(OutsideBloodCastleSound);
    }
    if (map < FirstChaosCastleMap || map > LastChaosCastleMap)
    {
        world.StopSound(FirstOutsideChaosCastleSound, true);
        world.StopSound(SecondOutsideChaosCastleSound, true);
        result.sounds.push_back(FirstOutsideChaosCastleSound);
        result.sounds.push_back(SecondOutsideChaosCastleSound);
    }
}

// 0x4c4981..0x4c49c9: the alpha at 0, the windows, the chosen ones, the Movement and the standing action.
Core::Expected<void, std::string> StopTheHero(const Kernel::WorldEntryResources& resources,
                                              const Models::Skeleton& player, WorldEntryResult& result)
{
    Kernel::ActorState& hero = HeroOf(resources);
    hero.alpha = 0.0f;
    if (auto closed = CloseTheWindows(resources); !closed.HasValue())
        return closed;
    Session::RuntimeStates& runtime = resources.world.States();
    runtime.session.byte6c8e4d = 0xff;
    resources.world.SelectedTargets().fill(-1);
    resources.world.Panels().repairMode = 0;
    runtime.items.field78abb10 = 0;
    hero.movement = 0;
    const auto stopped = Actors::SetActorStop(hero, StopContextOf(resources, player));
    if (!stopped.HasValue())
    {
        return Core::Unexpected(stopped.Error());
    }
    if (stopped.Value().sound)
    {
        result.sounds.push_back(*stopped.Value().sound);
    }
    return {};
}

Core::Expected<const Models::Skeleton*, std::string> PlayerSkeletonOf(const Kernel::WorldEntryResources& resources)
{
    const Models::Skeleton* player = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
    if (player == nullptr)
    {
        return Core::Unexpected(std::string("la entrada al mundo necesita Player.bmd (0x20a) para 0x4f2250"));
    }
    return player;
}
} // namespace

Core::Expected<WorldEntryResult, std::string> ApplyWorldEntry(const Protocol::FrontEnd::CharacterSelectResult& reply,
                                                              std::uint16_t playerKey,
                                                              const Kernel::WorldEntryResources& resources,
                                                              IWorldEntryPublisher& publisher)
{
    const auto player = PlayerSkeletonOf(resources);
    if (!player.HasValue())
    {
        return Core::Unexpected(player.Error());
    }
    // 0x4c405a: the left latch at zero before the stats.
    resources.world.Mouse().pendingClick = false;
    ApplyTheStats(reply, resources);
    if (auto loaded = LoadTheWorld(reply.map, playerKey, resources); !loaded.HasValue())
    {
        return Core::Unexpected(loaded.Error());
    }
    if (auto built = BuildTheHero(reply, playerKey, resources); !built.HasValue())
    {
        return Core::Unexpected(built.Error());
    }
    CopyTheIdentity(reply, resources);
    WorldEntryResult result;
    if (auto dressed = DressTheHero(resources, *player.Value(), result); !dressed.HasValue())
    {
        return Core::Unexpected(dressed.Error());
    }
    Combat::SetCombatActionSpeeds(resources.world);
    return SettleWorldEntry(std::move(result), resources, publisher);
}

Core::Expected<WorldEntryResult, std::string>
SettleWorldEntry(WorldEntryResult result, const Kernel::WorldEntryResources& resources, IWorldEntryPublisher& publisher)
{
    const auto player = PlayerSkeletonOf(resources);
    if (!player.HasValue())
    {
        return Core::Unexpected(player.Error());
    }
    PublishTheHero(resources);
    HeroOf(resources).byte1e3 = 0;
    CreateTheArrival(resources);
    // 0x4c4854: the 0x3d. Then 0x77f3b67 = 0 and 0x553780(1, 0), the IME: MuRet has neither.
    publisher.PublishWorldEntry();
    StartTheWait(resources);
    // 0x77f3b10 = 0 and 0x6c8dcc = 6 (its .data value), with no reader in MuRet. 0x4c4954: 0x420d60 with the published
    // hero, the raven if it holds 0x1c17 in its left hand.
    if (auto raven = RecreateTransitionRaven(HeroOf(resources), resources); !raven.HasValue())
    {
        return Core::Unexpected(raven.Error());
    }
    CreateTheArrival(resources);
    if (auto stopped = StopTheHero(resources, *player.Value(), result); !stopped.HasValue())
    {
        return Core::Unexpected(stopped.Error());
    }
    AskForTheSounds(resources.world.CurrentMap(), resources.world, result);
    // 0x4c4a19..0x4c4b0e, ResourceGuard's check, does nothing (Q-C147). 0x4c4b22..0x4c4b28: 0x65dc30, the map name
    // sign.
    Hud::ShowTheMapBanner(resources.world.Hud().mapBanner, resources.world.CurrentMap());
    // 0x4c4b2d..0x4c4b60: the welcome line, with format 0x6c83e0 and name 0x5767978.
    if (auto welcome = AddTheWelcomeLine(resources); !welcome.HasValue())
    {
        return Core::Unexpected(welcome.Error());
    }
    return result;
}
} // namespace Client::Session
