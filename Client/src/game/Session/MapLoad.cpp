#include "Session/MapLoad.h"
#include "Kernel/HelperTable.h"

#include "Sound/MapEnvironment.h"
#include "Sound/SoundCatalog.h"
#include "Audio/Playback.h"
#include "Audio/SoundDefinition.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Maps/WorldFolder.h"
#include "Maps/WorldLoadIdentity.h"
#include "Maps/MapId.h"
#include "Protocol/Events/Events.h"
#include "Actors/ActorCreation.h"
#include "Kernel/ActorState.h"
#include "Events/EventMapObject.h"
#include "Fauna/FaunaState.h"
#include "Kernel/DrawTailState.h"
#include "Pets/HelperTable.h"
#include "WorldObjects/MapModelEffectServices.h"
#include "Social/PersonalShopTitles.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldMap.h"
#include "Session/RuntimeStates.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Weather/Leaves.h"
#include "MapScripts/Kalima/KalimaWorld.h"
#include "Particles/Particles.h"
#include "Kernel/WorldObject.h"
#include "WorldObjects/WorldObjects.h"
#include "Terrain/FrontEndSides.h"
#include "Terrain/WorldTerrain.h"
#include "Terrain/TerrainState.h"
#include "Assets/FaunaModels.h"
#include "Effects/ModelEffects.h"
#include "Actors/Drawing/CharacterCloth.h"
#include "Events/EventsState.h"
#include "FrontEnd/SelectionState.h"
#include "Assets/WorldModels.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Session
{
namespace
{
// 0x510f70 walks up to 0x69780: 400 records of 0x438, one fewer than the pool.
constexpr std::size_t KilledActorCount = 400;
using Maps::CastleSiegeMap;
using Maps::CrywolfMap;
using Maps::DeviasMap;
using Maps::DevilSquareMap;
using Maps::FirstBloodCastleMap;
using Maps::FirstChaosCastleMap;
using Maps::LastBloodCastleMap;
using Maps::LastChaosCastleMap;
using Maps::LoginMap;
using Maps::NoriaMap;
constexpr std::uint8_t ChaosCastleAreaReset = 0xff;
// 0x5f831e..0x5f8342: (rand() % 4) · 0.25 in each of the 65,536 cells.
constexpr int GrassSteps = 4;
constexpr float GrassStep = 0.25f;

// The specials of 0x616ec0 (the second switch, 0x61733e) that it creates with 0x606660. Map 0 has none.
std::vector<Data::Terrain::TerrainObject> SpecialObjectsOf(Maps::MapId map)
{
    constexpr std::array<float, 3> NoAngle{};
    if (map == DeviasMap)
    {
        // 0x61744d: 0x201 y 0x202.
        return {Data::Terrain::TerrainObject{0x201, {19100.0f, 1600.0f, 270.0f}, NoAngle, 1.0f},
                Data::Terrain::TerrainObject{0x202, {19100.0f, 1700.0f, 270.0f}, NoAngle, 1.0f}};
    }
    if (map == NoriaMap)
    {
        // 0x6175ea..0x617626: z at 0 and the third angle at 10; then it asks for its five effects.
        return {Data::Terrain::TerrainObject{0x142, {22300.0f, 3000.0f, 0.0f}, {0.0f, 0.0f, 10.0f}, 1.0f}};
    }
    return {};
}

// The attribute and raw light tables only survive if Crywolf reuses the load paths (Q-C181).
void ForgetThePreviousTerrain(Kernel::WorldMap& loaded, Terrain::WorldTerrain& current, bool retainTerrainTables)
{
    loaded.grassOffsets.clear();
    Terrain::WorldTerrain terrain;
    if (retainTerrainTables)
    {
        terrain.attributes = std::move(current.attributes);
        terrain.rawLight = std::move(current.rawLight);
    }
    current = std::move(terrain);
}

std::string DescribeCreationError(WorldObjects::WorldObjectCreationError error)
{
    switch (error)
    {
    case WorldObjects::WorldObjectCreationError::UnsupportedEffect:
        return "un efecto que MuRet no crea";
    case WorldObjects::WorldObjectCreationError::UnsupportedMapHandler:
        return "un caso del mapa sin su estado (el asedio o el rand())";
    case WorldObjects::WorldObjectCreationError::InvalidAngle:
        return "un ángulo fuera de lo que porta ftol";
    }
    return "un caso desconocido";
}

// 0x606660 over each record, in order; it stops at the first MuRet does not create. DAT_006d5dc8 on creating
// (0x60685e): the lantern and the dragon's owner only run in the login and the selection.
WorldObjects::ObjectScene ObjectSceneOf(Kernel::SceneId scene)
{
    switch (scene)
    {
    case Kernel::SceneId::Login:
        return WorldObjects::ObjectScene::Login;
    case Kernel::SceneId::CharacterSelect:
        return WorldObjects::ObjectScene::CharacterSelect;
    default:
        return WorldObjects::ObjectScene::Other;
    }
}

// `random` is the CRT's rand(), or a generator of their own for objects the original does not create.
Core::Expected<void, std::string> CreateTheObjects(std::span<const Data::Terrain::TerrainObject> records,
                                                   const char* source, Kernel::WorldMap& loaded, Maps::MapId map,
                                                   const MapLoadContext& context, Crt::CrtRandom& random)
{
    WorldObjects::MapModelEffectServices services(loaded.effects, random);
    // 0x4294b0 reads byte 0x7239ec in each object of map 30 (0x42b480); no packet runs during the load.
    const std::uint8_t siegeState = context.world.CastleFlags().siegeActive ? 1 : 0;
    WorldObjects::WorldObjectCreationContext creation{.map = map,
                                                      .scene = ObjectSceneOf(context.scene),
                                                      .registrations = loaded.registrations,
                                                      .services = &services,
                                                      .random = &random,
                                                      .state7239Ec = &siegeState};
    WorldObjects::WorldObjectCreationResult created = WorldObjects::CreateWorldObjects(records, creation);
    for (Kernel::WorldObject& object : created.objects)
    {
        loaded.objects.push_back(std::move(object));
    }
    if (!created.failure)
    {
        return {};
    }
    const Data::Terrain::TerrainObject& record = records[created.failure->recordIndex];
    return Core::Unexpected("0x606660: el objeto " + std::to_string(created.failure->recordIndex) + " de " + source +
                            " (tipo " + std::to_string(record.type) + ") pide " +
                            DescribeCreationError(created.failure->error));
}

void FillTheGrassOffsets(std::vector<float>& offsets, Crt::CrtRandom& random)
{
    offsets.resize(Data::Terrain::TerrainCellCount);
    for (float& offset : offsets)
    {
        offset = static_cast<float>(random.Next() % GrassSteps) * GrassStep;
    }
}

// 0x42a760, with map 30, after 0x616ec0's specials and before reading the files: 0x7239f0 at 0 (0x42a795), the B9 02
// request (0x42a7d3..0x42aa52), the lancer 0x612d90(0x4d) on model 0x19f and its five objects with 0x606660
// (0x42aa70..0x42ab27), at (x; 11.300; 270), angles at 0 and scale 1. Byte 0x7239d8
// (CastleSiegeFlags::castleByte7239d8), which it also zeroes (0x42a78e), is written by 0x42d890 and read by 0x42da90
// with monsters 0x11e and 0x11f.
Core::Expected<void, std::string> PrepareTheCastleSiege(Kernel::WorldMap& loaded, Maps::MapId map,
                                                        const MapLoadContext& context)
{
    context.world.CastleFlags().siegeMusicTime = 0.0f;
    context.world.CastleFlags().castleByte7239d8 = 0;
    // 0x42a981: the B9 02 goes out only with the GS socket open (0x6c82a0 + 0xc not −1).
    if (context.requestCastleSiegeState)
        context.requestCastleSiegeState();
    // 0x42aa6b: WorldModels loads Monster78 for map 30 (Scenes/WorldModels.cpp), with the objects' textures.
    constexpr std::int16_t SpearmanModel = static_cast<std::int16_t>(Assets::SpearmanModel);
    constexpr float SpearmanY = 11300.0f;
    constexpr float SpearmanZ = 270.0f;
    constexpr std::array<float, 5> SpearmanX{6500.0f, 7100.0f, 9100.0f, 11800.0f, 12300.0f};
    std::vector<Data::Terrain::TerrainObject> spearmen;
    for (const float x : SpearmanX)
        spearmen.push_back(Data::Terrain::TerrainObject{SpearmanModel, {x, SpearmanY, SpearmanZ}, {}, 1.0f});
    return CreateTheObjects(spearmen, "los lanceros de 0x42a760", loaded, map, context, context.random);
}

// The .att and the light the load asks for (0x61a6d0..0x61a74d and 0x61a8c0..0x61a910): the world's, except on 34 with
// Crywolf's state at 1 or 2 (EncTerrain351/352.att and TerrainLight1/2).
struct TerrainFileNames
{
    std::optional<std::int32_t> attributesNumber;
    std::string_view lightName = "TerrainLight";
    bool reusePreviousPaths = false;
};

// What does not depend on a frontier map: the terrain, the .obj and its objects.
Core::Expected<void, std::string> LoadTheFiles(const MapLoadContext& context, Kernel::WorldMap& loaded, Maps::MapId map,
                                               const TerrainFileNames& names)
{
    const auto folderMap = static_cast<std::uint8_t>(map);
    auto& fatalMessage = context.world.FatalDataMessage();
    auto terrain = Terrain::LoadWorldTerrainLayout(context.dataRoot, folderMap, context.terrain.current, fatalMessage,
                                                   names.attributesNumber, names.reusePreviousPaths);
    if (!terrain.HasValue())
    {
        return Core::Unexpected(terrain.Error());
    }
    auto records = Terrain::LoadWorldObjects(context.dataRoot, folderMap, &fatalMessage);
    if (!records.HasValue())
    {
        return Core::Unexpected(records.Error());
    }
    loaded.objectRecords = std::move(records).Value();
    if (auto created = CreateTheObjects(loaded.objectRecords, "EncTerrain.obj", loaded, map, context, context.random);
        !created.HasValue())
        return created;
    // ADR 0031 decision 9: MuRet's own objects past the 4:3 sides, after the file's, with a rand() of their own so the
    // CRT's sequence stays the original's.
    const std::size_t firstAdded = loaded.objects.size();
    Crt::CrtRandom addedRandom;
    if (auto added = CreateTheObjects(Terrain::AddedObjectsOf(map), "MuRet", loaded, map, context, addedRandom);
        !added.HasValue())
        return added;
    for (std::size_t index = firstAdded; index < loaded.objects.size(); ++index)
        loaded.objects[index].addedByMuRet = true;
    return Terrain::LoadWorldTerrainSurface(context.dataRoot, folderMap, context.terrain.current, fatalMessage,
                                            names.lightName, names.reusePreviousPaths);
}
} // namespace

void KillOtherActors(Kernel::WorldState& world, std::int32_t key)
{
    const std::span<Kernel::ActorState, Kernel::ActorPoolSize> actors = world.Actors();
    for (std::size_t slot = 0; slot < KilledActorCount; ++slot)
    {
        Kernel::ActorState& actor = actors[slot];
        const auto actorKey = static_cast<std::int32_t>(static_cast<std::int16_t>(actor.key));
        if (actor.alive && actorKey != key)
        {
            actor.alive = false;
            // 0x510f99: 0x401040, the record's named bones.
            Actors::ForgetNamedBones(world, slot);
            Kernel::TurnOffHelpersOf(world.Helpers(), slot);
        }
        // 0x510fc2..0x510fc3: 0x421d60 also with the dead and those keeping their key, then 0x414340 (0x510fd2), the
        // GMs' layer.
        world.ActorCloths()[slot] = {};
        actor.darkSpirit.reset();
        Kernel::ReleaseTheLayer(actor);
    }
}

void ReleaseTheMapObjects(Kernel::WorldMap& loaded)
{
    loaded.effects.Clear();
    loaded.objects.clear();
    loaded.objectRecords.clear();
    // 0x60719c..0x6071ac: only the alive byte of the 200 records; the other fields survive.
    for (Kernel::WorldObjectRegistration& entry : loaded.registrations.entries)
    {
        entry.active = 0;
    }
}

void ClearWorldTransientPools(Kernel::WorldState& world)
{
    world.Fauna().Clear();
    world.Leaves().Clear();
    world.Particles().Clear();
    for (auto& number : world.DrawTail().damage)
        number.alive = false;
    for (auto& joint : world.DrawTail().joints)
        joint.alive = false;
    for (auto& ribbon : world.DrawTail().ribbons)
        ribbon.alive = false;
}

void ReleaseTheFrontEndWorld(Kernel::WorldState& world)
{
    constexpr std::int32_t NoKey = -1;
    ReleaseTheMapObjects(world.Map());
    ClearWorldTransientPools(world);
    KillOtherActors(world, NoKey);
}

namespace
{
TerrainFileNames TerrainFileNamesOf(Maps::MapId map, std::uint8_t crywolfState, bool reusePreviousPaths,
                                    bool siegeActive)
{
    // 0x61a6d0: 0x42fe50 reads Crywolf's state after the .map. With 0 (the .bss's, Q-C340) map 34 loads
    // EncTerrain35.att and TerrainLight; with 1 and 2 (the BD 00, 0x42fe80), EncTerrain351/352.att (world · 10 + state,
    // 0x61a706, 0x61a710) and TerrainLight1/2 (0x61a8d2, 0x61a8dd). With 3 or more, the .att by the .map's path and the
    // light by TerrainHeight.bmp's (0x63b490 makes it OZJ).
    TerrainFileNames names;
    if (map == CrywolfMap)
    {
        if (reusePreviousPaths)
        {
            names.reusePreviousPaths = true;
            names.lightName = "TerrainHeight";
        }
        else if (crywolfState != Protocol::Events::CrywolfPeaceState)
        {
            names.attributesNumber =
                static_cast<std::int32_t>(Maps::WorldFolderNumber(Maps::LowByte(CrywolfMap))) * 10 + crywolfState;
            names.lightName =
                crywolfState == Protocol::Events::CrywolfOccupiedState ? "TerrainLight1" : "TerrainLight2";
        }
    }
    // 61a6ea/61a8af: the active state picks 312 and TerrainLight2; MAP and OBJ keep world 31.
    if (map == CastleSiegeMap && siegeActive)
    {
        constexpr std::int32_t WarAttributes = 312;
        names.attributesNumber = WarAttributes;
        names.lightName = "TerrainLight2";
    }
    return names;
}

// 0x61a5df: the objects take their texture slots before any later packet creates a character.
Core::Expected<void, std::string> LoadTheObjectModels(Maps::MapId map, const MapLoadContext& context)
{
    if (!context.objectModels)
        return {};
    return context.objectModels(map);
}

Core::Expected<void, std::string> CreateTheKalimaWorld(Kernel::WorldMap& loaded, Maps::MapId map)
{
    // 0x61a920 then 0x4377a0: earlier errors keep 0x723c48; only here does 0x4378c0 release it.
    loaded.kalima.reset();
    if (Maps::IsKalimaMap(map))
    {
        try
        {
            loaded.kalima = std::make_unique<MapScripts::Kalima::KalimaWorld>(map);
        }
        catch (const std::bad_alloc&)
        {
            return Core::Unexpected(std::string("0x4377a0: no se pudo reservar el mundo de Kalima"));
        }
    }
    return {};
}
// The map's echo or muffle (ADR 0037, MuRet's) and its sounds (0x616ec0's branches).
void PrepareTheMapsAudio(Kernel::WorldState& world, Maps::MapId map)
{
    Audio::IPlayback* audio = world.AudioPlayback();
    if (audio == nullptr)
        return;
    audio->SetEnvironment(Sound::MapEnvironment(map));
    for (const Audio::SoundDefinition& sound : Sound::WorldSoundsForMap(map))
        audio->RegisterSound(sound.id, sound.path);
}
} // namespace

Core::Expected<void, std::string> LoadMap(std::uint8_t argumentMap, const MapLoadContext& context)
{
    if (context.world.AudioPlayback() != nullptr)
    {
        context.world.AudioPlayback()->ReleaseWorldSounds();
        if (context.faunaModels == nullptr)
            return Core::Unexpected(std::string("0x61a560: no fauna models (0x5769ad8)"));
        context.faunaModels->ResetSoundRegistrationStamps();
    }
    context.world.CurrentMap() = Maps::MapAtWorldLoadStart(Maps::MapId{argumentMap}, context.world.CurrentMap());
    const Maps::MapId map = context.world.CurrentMap();
    PrepareTheMapsAudio(context.world, map);
    const std::uint8_t crywolfState = context.world.Crywolf().state;
    const bool reusePreviousPaths = map == CrywolfMap && crywolfState > Protocol::Events::CrywolfWarState;
    Kernel::WorldMap& loaded = context.world.Map();
    // Invalidated per attempt, even when it fails before reaching 0x4377a0. Uses no CRT.
    ++loaded.loadRevision;
    ReleaseTheMapObjects(loaded);
    // 0x61a58c and 0x61a591.
    if (context.faunaModels != nullptr)
        context.faunaModels->ReleaseTheCreatureModels();
    ClearWorldTransientPools(context.world);
    ForgetThePreviousTerrain(loaded, context.terrain.current, reusePreviousPaths);
    if (context.scene != Kernel::SceneId::CharacterSelect)
    {
        // The DWORD 0x57678bc holds the key unsigned.
        KillOtherActors(context.world, static_cast<std::int32_t>(context.playerKey));
    }
    // 0x61a5b5..0x61a5bc, in the selection too: 0x451590 leaves only the hero's shop sign.
    Social::KeepTheHeroShopTitle(context.world);
    if (map == LoginMap)
    {
        return Core::Unexpected(std::string("0x616ec0: los especiales del mapa 55 (0x6188ae) no están leídos"));
    }
    if (auto models = LoadTheObjectModels(map, context); !models.HasValue())
        return models;
    const std::vector<Data::Terrain::TerrainObject> specials = SpecialObjectsOf(map);
    if (auto created = CreateTheObjects(specials, "los especiales de 0x616ec0", loaded, map, context, context.random);
        !created.HasValue())
    {
        return created;
    }
    if (map == CastleSiegeMap)
    {
        if (auto prepared = PrepareTheCastleSiege(loaded, map, context); !prepared.HasValue())
            return prepared;
    }
    FillTheGrassOffsets(loaded.grassOffsets, context.random);
    const TerrainFileNames names =
        TerrainFileNamesOf(map, crywolfState, reusePreviousPaths, context.world.CastleFlags().siegeActive);
    if (auto files = LoadTheFiles(context, loaded, map, names); !files.HasValue())
    {
        return files;
    }
    return CreateTheKalimaWorld(loaded, map);
}

Core::Expected<void, std::string> LoadTheSelectionMap(std::uint8_t map, const FrontEnd::SelectionMapLoad& load)
{
    return LoadMap(map, {.dataRoot = load.dataRoot,
                         .world = load.world,
                         .terrain = load.terrain,
                         .scene = Kernel::SceneId::CharacterSelect,
                         .playerKey = 0,
                         .random = load.random,
                         .faunaModels = load.faunaModels});
}

void ArmEventMapObject(Maps::MapId map, Kernel::WorldState& world)
{
    Session::RuntimeStates& runtime = world.States();
    // 0x447d84..0x447de2: the argument between 11 and 17, the vtable 0x6b8c30.
    if (map >= FirstBloodCastleMap && map <= LastBloodCastleMap)
    {
        runtime.events.eventObject = Events::EventMapObject{.kind = Events::EventMapKind::BloodCastle};
        return;
    }
    // 0x447de7..0x447e1b: the current world (not the argument) between 18 and 23; 0x404d60 sets 0x6c634c to 0xff.
    if (world.CurrentMap() >= FirstChaosCastleMap && world.CurrentMap() <= LastChaosCastleMap)
    {
        runtime.events.eventObject = Events::EventMapObject{.kind = Events::EventMapKind::ChaosCastle};
        runtime.events.chaosCastleArea = ChaosCastleAreaReset;
        return;
    }
    // 0x447e47..0x447e8d: the argument at 9, the vtable 0x6b8c1c.
    if (map == DevilSquareMap)
        runtime.events.eventObject = Events::EventMapObject{.kind = Events::EventMapKind::DevilSquare};
}
} // namespace Client::Session
