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
#include "Kernel/WorldRuntime.h"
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
// 0x4c44b3: el héroe sale de los 400 primeros registros del pool.
constexpr int HeroSlots = 400;
// 0x4c44c2..0x4c44d1: (dirección − 1) · 45, con 0x6b87d4 (1) y 0x6b8848 (45).
constexpr double DirectionOffset = 1.0;
constexpr double DegreesPerDirection = 45.0;
// 0x4c48eb: el contador de la espera en 30.
constexpr std::int32_t EntryWait = Kernel::WaitDrawThreshold;
// 0x4c49d6..0x4c4a11: los sonidos fuera de Blood Castle (11 a 17) y de Chaos Castle (18 a 23).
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
    return world.Actors()[static_cast<std::size_t>(world.Runtime().heroSlot)];
}

Actors::ActorStopContext StopContextOf(const Kernel::WorldEntryResources& resources, const Models::Skeleton& player)
{
    return Actors::ActorStopContext{.runtime = resources.world.Runtime(),
                                    .scene = Kernel::SceneId::Game,
                                    .playerSkeleton = player,
                                    .items = resources.items,
                                    .random = resources.cloth.random,
                                    .terrainWalls = Kernel::TerrainOf(resources).attributes
                                                        ? &Kernel::TerrainOf(resources).attributes->cells
                                                        : nullptr};
}

// 0x4c40cb..0x4c41c4: abre el registro propio, copia los stats y lo cierra (el primer cierre en línea).
void ApplyTheStats(const Protocol::FrontEnd::CharacterSelectResult& reply, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    const Models::LogicalAccess access(world.Runtime().ownRecordDepth, resources.cloth.random,
                                       Models::OwnRecordCloseRandoms);
    world.OwnCharacter().ApplyStats(reply, resources.log);
}

// 0x4c41cf..0x4c44a8: the current world, 0x61a560, the C1 04 BD 00 on map 34 (0x4c41e1) and 0x447d70. The reply
// arrives in scene 5.
Core::Expected<void, std::string> LoadTheWorld(std::uint8_t map, std::uint16_t playerKey,
                                               const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    world.Runtime().map = map;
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
                                                    .faunaModels = &resources.states->assets.fauna});
    if (!loaded.HasValue())
    {
        return loaded;
    }
    if (world.Runtime().map == Maps::CrywolfMap && resources.requestCrywolfState)
    {
        resources.requestCrywolfState();
    }
    resources.selection.BorrowTerrain(world.Runtime().map, &terrain.current);
    resources.cameraInput.map = static_cast<std::uint8_t>(world.Runtime().map);
    ArmEventMapObject(world.Runtime().map, world.Runtime());
    return {};
}

// 0x4c44ad..0x4c4516: el lugar del héroe, su construcción y la clave del jugador. Una segunda respuesta
// sortea otro lugar sin mirar el del héroe anterior, que tiene la misma clave y sobrevive a 0x510f70 en
// el suyo (Q-C196); si cae en el mismo, 0x511290 lo reconstruye ahí.
Core::Expected<void, std::string> BuildTheHero(const Protocol::FrontEnd::CharacterSelectResult& reply,
                                               std::uint16_t playerKey, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    world.Runtime().heroSlot = resources.cloth.random.Next() % HeroSlots;
    const auto angle =
        static_cast<float>((static_cast<double>(reply.direction) - DirectionOffset) * DegreesPerDirection);
    Kernel::ActorState& hero = HeroOf(resources);
    const Actors::ActorConstructionContext construction{.terrain = Kernel::TerrainOf(resources),
                                                        .map = world.Runtime().map,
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

// 0x4c4522..0x4c470b: la clase del registro propio y la piel en 0 (el segundo cierre en línea), y
// después el PK, el CtlCode y +0x88.
void CopyTheIdentity(const Protocol::FrontEnd::CharacterSelectResult& reply,
                     const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::ActorState& hero = HeroOf(resources);
    {
        const Models::LogicalAccess access(world.Runtime().ownRecordDepth, resources.cloth.random,
                                           Models::OwnRecordCloseRandoms);
        hero.characterClass = world.OwnCharacter().characterClass;
        hero.skin = 0;
    }
    hero.pk = reply.pk;
    hero.controlCode = reply.controlCode;
    hero.byte88 = 1;
}

// 0x4c4712: 0x512a30 con el héroe publicado de antes (0x743a170 cambia recién en 0x4c4725): el lugar 0 de
// WinMain en la primera respuesta y el héroe anterior en una segunda. 0x550d10 le pone a ese el +0x358
// (0x40d010, Q-C197). Si el lugar del héroe es el del publicado, 0x505820 corre ahí; si no, 0x550990 lee
// lo que dejó el último dibujo de los personajes: el de la selección o el del último jugador que dibujó el
// juego (Q-C188).
Core::Expected<void, std::string> DressTheHero(const Kernel::WorldEntryResources& resources,
                                               const Models::Skeleton& player, WorldEntryResult& result)
{
    Kernel::WorldState& world = resources.world;
    const Actors::ActorEquipmentContext equipment{.own = world.OwnCharacter(),
                                                  .ownRecordAccesses = world.Runtime().ownRecordDepth,
                                                  .publishedHero = world.Hero(),
                                                  .fullSetScan = world.Runtime().fullSetScan,
                                                  .stop = StopContextOf(resources, player),
                                                  .itemSetTables = resources.itemSetTables,
                                                  .itemSets = &world.ItemSets(),
                                                  .held = Player::HeldItemOf(world.Runtime())};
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

// 0x4c4725..0x4c481e: el héroe publicado, también para la cámara; el nombre y el equipo vaciado, con
// el tercer cierre en línea.
void PublishTheHero(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    world.Runtime().hero = static_cast<std::size_t>(world.Runtime().heroSlot);
    Kernel::ActorState& hero = HeroOf(resources);
    resources.cameraInput.hero = hero.position;
    if (const auto& attributes = Kernel::TerrainOf(resources).attributes)
    {
        const std::size_t cell = Data::Terrain::CellIndex(hero.cellX, hero.cellY);
        resources.cameraInput.cellAttribute = static_cast<std::uint8_t>(attributes->cells[cell]);
    }
    const Models::LogicalAccess access(world.Runtime().ownRecordDepth, resources.cloth.random,
                                       Models::OwnRecordCloseRandoms);
    Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    std::copy_n(own.name.begin(), hero.name.size(), hero.name.begin());
    own.ClearEquipmentForEntry();
}

// 0x4c4823..0x4c484b y 0x4c4959..0x4c4971: 0x518cf0(0x61f, posición, ángulos, luz, 0, héroe, −1, …).
// Con la tabla llena no crea nada, como el original.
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

// 0x4c486d..0x4c4935: abre el contador, lo pone en 30 y lo cierra (0x412890).
void StartTheWait(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    const Models::LogicalAccess access(runtime.movement.warpDepth, resources.cloth.random,
                                       Models::SmallLogicalCloseRandoms);
    runtime.movement.warpCounter = EntryWait;
}

// 0x4c4987: 0x657a90 cierra los paneles abiertos y el diálogo de los paneles; con todo cerrado, los 2 rand() de las
// consultas del comercio y de la tienda de NPC.
Core::Expected<void, std::string> CloseTheWindows(const Kernel::WorldEntryResources& resources)
{
    Ui::PanelRegistry panels(resources.world, resources.cloth.random);
    return panels.CloseAll();
}

// 0x4c49e7..0x4c4a16: detener con rewind las pistas fuera de los mapas de evento.
void AskForTheSounds(std::int32_t map, Kernel::WorldRuntime& runtime, WorldEntryResult& result)
{
    if (map < FirstBloodCastleMap || map > LastBloodCastleMap)
    {
        runtime.StopSound(OutsideBloodCastleSound, true);
        result.sounds.push_back(OutsideBloodCastleSound);
    }
    if (map < FirstChaosCastleMap || map > LastChaosCastleMap)
    {
        runtime.StopSound(FirstOutsideChaosCastleSound, true);
        runtime.StopSound(SecondOutsideChaosCastleSound, true);
        result.sounds.push_back(FirstOutsideChaosCastleSound);
        result.sounds.push_back(SecondOutsideChaosCastleSound);
    }
}

// 0x4c4981..0x4c49c9: el alpha en 0, las ventanas, los elegidos, el Movement y la acción de parado.
Core::Expected<void, std::string> StopTheHero(const Kernel::WorldEntryResources& resources,
                                              const Models::Skeleton& player, WorldEntryResult& result)
{
    Kernel::ActorState& hero = HeroOf(resources);
    hero.alpha = 0.0f;
    if (auto closed = CloseTheWindows(resources); !closed.HasValue())
        return closed;
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    runtime.session.byte6c8e4d = 0xff;
    runtime.selectedTargets.fill(-1);
    runtime.panels.repairMode = 0;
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
    // 0x4c405a: el latch izquierdo en cero antes de los stats.
    resources.world.Runtime().mouse.pendingClick = false;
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
    // 0x4c4854: el 0x3d. Después, 0x77f3b67 = 0 y 0x553780(1, 0), el IME: MuRet no tiene ni uno ni otro.
    publisher.PublishWorldEntry();
    StartTheWait(resources);
    // 0x77f3b10 = 0 y 0x6c8dcc = 6 (su valor de la .data), sin quién los lea en MuRet.
    // 0x4c4954: 0x420d60 con el héroe publicado, el cuervo si lleva el 0x1c17 en la mano izquierda.
    if (auto raven = RecreateTransitionRaven(HeroOf(resources), resources); !raven.HasValue())
    {
        return Core::Unexpected(raven.Error());
    }
    CreateTheArrival(resources);
    if (auto stopped = StopTheHero(resources, *player.Value(), result); !stopped.HasValue())
    {
        return Core::Unexpected(stopped.Error());
    }
    AskForTheSounds(resources.world.Runtime().map, resources.world.Runtime(), result);
    // 0x4c4a19..0x4c4b0e, el chequeo de ResourceGuard, no hace nada (Q-C147). 0x4c4b22..0x4c4b28: 0x65dc30, el cartel
    // con el nombre del mapa.
    Hud::ShowTheMapBanner(resources.world.Runtime().hud.mapBanner, resources.world.Runtime().map);
    // 0x4c4b2d..0x4c4b60: el renglón de bienvenida, con el formato 0x6c83e0 y el nombre 0x5767978.
    if (auto welcome = AddTheWelcomeLine(resources); !welcome.HasValue())
    {
        return Core::Unexpected(welcome.Error());
    }
    return result;
}
} // namespace Client::Session
