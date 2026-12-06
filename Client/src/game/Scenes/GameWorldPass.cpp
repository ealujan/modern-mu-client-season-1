#include "Render/ModelFog.h"

#include "Actors/ActorPickingBox.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Assets/ModelTextureTable.h"
#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Effects/GroundEffectDrawing.h"
#include "Effects/HighModelEffects.h"
#include "Events/ChaosCastle/ChaosCastle.h"
#include "Events/EventsState.h"
#include "Fauna/FaunaDrawing.h"
#include "Fauna/FaunaEffects.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/ObjectPass.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "MapScripts/CastleSiege/CastleSiegeObjectStep.h"
#include "MapScripts/Crywolf/CrywolfWater.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelBatch.h"
#include "Render/ReferenceScreen.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameSceneFrameProjection.h"
#include "Scenes/GameStages.h"
#include "Scenes/SceneContext.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Terrain/GroundMarks.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/TerrainPickingSegment.h"
#include "Ui/GameCursor.h"
#include "Ui/Widget.h"
#include "Weather/WeatherState.h"
#include "WorldObjects/WorldObjectsDrawing.h"
#include "WorldObjects/WorldObjectsState.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

// 0x637410: the world pass of the game's draw (06, "El dibujo del juego"), from the fog (0x63741d) to the characters
// (0x6374dd); the tail's stages are in GameSceneTail.cpp.
namespace Client::Scenes
{
namespace
{
// 0x5fc33e: map 7 has no grass pass (its water goes with 0x5fa4b0, Terrain::DrawTerrainCell).
constexpr Maps::MapId AnimatedWaterMap = Maps::AtlansMap;
// 0x6374bb
constexpr Maps::MapId WithoutTerrainMap = Maps::IcarusMap;
// 0x5f8928..0x5f8947: 0x6c9d58, the grass pass, stays at 0 on maps 18 to 23 and on 30.
constexpr Maps::MapId FirstWithoutGrassMap = Maps::FirstChaosCastleMap;
constexpr Maps::MapId LastWithoutGrassMap = Maps::LastChaosCastleMap;
// 0x63741d: on map 30 the draw sets or removes the fog (0x42b0a0).
constexpr Maps::MapId CastleMap = Maps::CastleSiegeMap;
// 0x42b0a0 with the color 0x63746b..0x63747a builds on the stack, (0, 0, 0): glFogf(GL_FOG_MODE, GL_LINEAR), from
// 2000 (0x44fa0000) to 2700 (0x4528c000).
constexpr Render::ModelFog CastleSiegeFog{.color = glm::vec3(0.0f), .start = 2000.0f, .end = 2700.0f};
// 0x425070: 33 shares with 54 the object cases of 0x4250f0.
using Maps::AidaMap;
// 0x43ff10: Land of Trials, with its cases at 0x43ffc0, 0x4401e0 and 0x4403b0.
using Maps::LandOfTrialsMap;
// 0x4303c0: Crywolf, with its cases at 0x4303e0, 0x430510 and 0x4306a0 and its water's bubbles (0x5fa695).
using Maps::CrywolfMap;
// The reference maps, the only ones with the object cases in the game (0x6046a0 and 0x604ab0).
using Maps::LorenciaMap;
using Maps::LostTowerMap;
// The Arena (World7): its cases in 0x604ab0 (0x6054fd) and 0x602ed0 (0x6039cb).
using Maps::ArenaMap;
// 0x63741d..0x637466 and 0x6375ea..0x63763a: map 30 (0x6c9dd0) and the published hero (0x743a170) in
// MapScripts::CastleSiege::InTheCastleSiegeFog's rectangle. Each read rereads both.
bool HeroInTheCastleSiegeFog(const Kernel::WorldState& world)
{
    return world.CurrentMap() == CastleMap && MapScripts::CastleSiege::InTheCastleSiegeFog(world.Hero().position);
}

// 0x5f8928..0x5f8947: 0x6c9d58, which 0x5f87b0 turns on outside maps 18 to 23 and 30.
bool HasTheGrassPass(Maps::MapId map)
{
    return !(map >= FirstWithoutGrassMap && map <= LastWithoutGrassMap) && map != CastleMap;
}

// 0x6374c6: what 0x5fc260(0) draws the terrain with: the current map's, with the frame's light, tiles and water.
Terrain::TerrainView DrawnTerrainViewOf(GameFrame& frame)
{
    const Terrain::WorldTerrain& terrain = MapTerrain(frame);
    Terrain::TerrainView view;
    view.mapping = terrain.mapping.get();
    view.heights = terrain.heights.get();
    view.attributes = terrain.attributes.get();
    view.lighting = &FrameLighting(frame);
    view.tiles = frame.tiles.Sizes();
    view.map = static_cast<std::uint8_t>(frame.context.world->CurrentMap());
    view.fixedHeight = CameraState(frame).fixedHeight;
    // 0x5fa973: on map 7 the water goes with 0x5fa4b0 and the caustic of DAT_07d2d360's frame.
    view.waterFrame = FrameCloth(frame).waterTextureFrame;
    return view;
}

// The frame clock in whole ms, as the terrain's cells, the objects and the ground effects read it.
float FrameMillisecondsOf(const Render::Frame::SceneCanvas& canvas)
{
    return static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count());
}

// 0x5fc2d4..0x5fc2de: 0x5fc190(0), the opaque and the alpha pass of each cell. 0x5fa83f: 0x5fa830 calls 0x405e00(x, y)
// with each cell it draws, and on maps 18 to 23 takes rand() (and, with rand() % 8 at 0, the area at 0, 3 or 6 and
// the cell in one of its rectangles, the stone and the shake, Q-C229). The others do not call it in MuRet: it takes
// nothing.
Core::Expected<void, std::string> DrawTheTerrainCells(GameFrame& frame, const Terrain::TerrainView& view)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Maps::MapId map = frame.context.world->CurrentMap();
    const Terrain::TerrainPolygon& polygon = frame.drawPolygon;
    if (Maps::IsChaosCastle(map))
    {
        const float frameClock = FrameMillisecondsOf(canvas);
        const Events::ChaosCastle::ChaosCastleCellContext cellContext{
            .area = frame.context.world->States().events.chaosCastleArea,
            .heroZ = frame.context.world->Hero().position.z,
            .random = &FrameCloth(frame).random,
            .particles = &FrameParticles(frame),
            .worldClock = std::cref(frameClock),
            .cameraShake = frame.projectingFrame ? &frame.projection->cameraShake : &CameraInputState(frame).shake};
        if (auto drawn = Terrain::DrawTerrain(canvas.models, view, frame.terrainRange, polygon, frame.water,
                                              [&cellContext](std::uint8_t x, std::uint8_t y)
                                              { return Events::ChaosCastle::StepChaosCastleCell(x, y, cellContext); });
            !drawn.HasValue())
            return Core::Unexpected(drawn.Error() + ", en el " + MapText(map));
        return {};
    }
    if (map == CrywolfMap)
    {
        // 0x5fa695: on 34, the water UVs take rand() and release the 0x698/0 bubbles
        // (MapScripts/Crywolf/CrywolfWater.h).
        const float frameClock = FrameMillisecondsOf(canvas);
        const Kernel::ActorState& hero = frame.context.world->Hero();
        const MapScripts::Crywolf::CrywolfWaterContext waterContext{.heroZ = hero.position.z,
                                                                    .heroAngles = hero.angles,
                                                                    .random = &FrameCloth(frame).random,
                                                                    .particles = &FrameParticles(frame),
                                                                    .worldClock = std::cref(frameClock)};
        if (auto drawn =
                Terrain::DrawTerrain(canvas.models, view, frame.terrainRange, polygon, frame.water,
                                     [&view, &waterContext](std::uint8_t x, std::uint8_t y)
                                     { return MapScripts::Crywolf::StepCrywolfWaterCell(view, x, y, waterContext); });
            !drawn.HasValue())
            return Core::Unexpected(drawn.Error() + ", en el " + MapText(map));
        return {};
    }
    Terrain::DrawTerrain(canvas.models, view, frame.terrainRange, polygon, frame.water);
    return {};
}

// 0x5fc32b..0x5fc353: with 0x620a00(1)'s blending, 0x6c9d58 and outside map 7, the grass pass (0x5fc190 with
// 0x7d0d31c at 2) on the same cells. It takes no rand(): 0x405e00 only does on maps 18 to 23, which do not have this
// pass.
Core::Expected<void, std::string> DrawTheGrass(GameFrame& frame, const Terrain::TerrainView& view)
{
    const Maps::MapId map = frame.context.world->CurrentMap();
    if (!HasTheGrassPass(map) || map == AnimatedWaterMap)
        return {};
    const Terrain::TerrainGrass grass{.heights = frame.tiles.GrassHeights(),
                                      .offsets = frame.context.world->Map().grassOffsets};
    if (auto grown =
            Terrain::DrawGrass(frame.canvas->models, view, frame.terrainRange, frame.drawPolygon, frame.water, grass);
        !grown.HasValue())
        return Core::Unexpected(grown.Error() + ", en el pase del pasto del " + MapText(map));
    return {};
}

// 0x5fc35b..0x5fc36a: 0x549130, the world's ground marks, which the map load does not empty (Q-C228), without depth
// test (0x620870) and with culling (0x6208d0), which 0x549130's blending turns off; then the depth test back
// (0x620850).
Core::Expected<void, std::string> DrawTheGroundMarks(GameFrame& frame)
{
    Render::ModelBatch& models = frame.canvas->models;
    Render::ModelDrawState marksState = models.State();
    marksState.depthTest = false;
    marksState.cullEnabled = true;
    models.SetState(marksState);
    // The slot's byte +0x28, from the shared texture table (0x7d3a198, seeded in Enter with what GameModels uploaded):
    // Effect\blood01.tga at 0x5e3 (0x61d7aa, EffectTextureSet). A slot that was not uploaded (another type, or the
    // missing file) stops (08 P-C49).
    const Assets::ModelTextureTable& textureTable = LoadedFaunaModels(frame).TextureTable();
    const auto components = [&textureTable](std::int32_t slot) -> std::optional<std::uint8_t>
    {
        const auto metadata = textureTable.Metadata(static_cast<std::uint32_t>(slot));
        return metadata ? std::optional(metadata->components) : std::nullopt;
    };
    if (auto marked = Terrain::DrawGroundMarks(models, frame.context.states->terrain.groundMarks,
                                               *MapTerrain(frame).heights, components);
        !marked.HasValue())
        return Core::Unexpected(marked.Error() + ", en el " + MapText(frame.context.world->CurrentMap()));
    Render::ModelDrawState afterMarks = models.State();
    afterMarks.depthTest = true;
    models.SetState(afterMarks);
    return {};
}

// 0x6374ce: the maps whose .obj objects MuRet draws: 0 to 4, 6 to 23, 30, 31, 33, 34 and Kalima.
bool HasTheObjectCases(Maps::MapId map)
{
    return (map >= LorenciaMap && map <= LostTowerMap) || (map >= ArenaMap && map <= Maps::LastChaosCastleMap) ||
           map == CastleMap || map == LandOfTrialsMap || map == AidaMap || map == CrywolfMap || Maps::IsKalimaMap(map);
}

// The objects' sounds, only in a drawn frame that is not the projection's.
std::function<void(Audio::SoundId)> SoundRequesterOf(GameFrame& frame)
{
    return [&frame](Audio::SoundId sound)
    {
        if (frame.drawFrames > 0 && !frame.projectingFrame)
        {
            frame.context.world->Fauna().Sound(sound.Value(), nullptr);
            frame.context.world->RequestSound(sound);
        }
    };
}

// What 0x6046a0 reads of the frame. The terrain light at a point (0x5f99e0) reads the dynamic buffer 0x7b4ccc4: the
// step adds the lights of the fires, the lamps and the fauna to the dynamic buffer. The world clock (0x5767b88), the
// frame's, like the camera's.
Kernel::GameObjectPass ObjectPassOf(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    const Kernel::ActorState& hero = world.Hero();
    const auto systemTime = static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(frame.canvas->frameClock).count());
    return Kernel::GameObjectPass{
        .map = static_cast<std::uint8_t>(world.CurrentMap()),
        .originalFrame = frame.drawFrames > 0,
        .random = &FrameCloth(frame).random,
        .heroClass = hero.characterClass,
        .ownLevel = world.OwnCharacter().level,
        .ownRecordDepth = frame.projectingFrame ? &frame.projection->ownRecordDepth : &world.OwnRecordDepth(),
        .worldClock = FrameMillisecondsOf(*frame.canvas),
        .particles = &FrameParticles(frame),
        .onPose = [&frame](const Actors::Drawing::DrawnObject& drawn)
        { return Actors::Drawing::PublishPose(FramePoseCarry(frame), frame.worldModels, drawn, true); },
        .sprites = &FrameSpritesForDraw(frame),
        .retainedPose = &FramePoseCarry(frame),
        .createJoint = [&frame](const Kernel::JointRequest& request) -> Core::Expected<void, std::string>
        {
            const auto created = Joints::CreateFaunaJoint(FrameTail(frame).joints, request, FrameCloth(frame).random);
            if (!created.HasValue())
                return Core::Unexpected(created.Error());
            return {};
        },
        .modelState = &FrameModelState(frame),
        .publishProjectedPose = true,
        .waterTextureFrame = FrameCloth(frame).waterTextureFrame,
        .hero = &hero,
        .kalima = FrameKalima(frame),
        .requestSound = SoundRequesterOf(frame),
        .effects = &FrameEffects(frame),
        .effectSpawner = &frame.effectSpawner,
        // Q-C304: Aida's 0x46 reads timeGetTime (0x6b8544); MuRet lends it the draw clock.
        .systemTime = [systemTime]() { return systemTime; },
        .scene = static_cast<std::int32_t>(Kernel::SceneId::Game),
        .terrainHeight =
            [&frame](float x, float y)
        {
            const Terrain::WorldTerrain& terrain = MapTerrain(frame);
            return static_cast<float>(
                Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes, x, y, CameraState(frame).fixedHeight));
        },
        .chaosCastleArea = world.States().events.chaosCastleArea,
        .siegeActive = world.CastleFlags().siegeActive,
        .objectDrawCounter = &world.States().worldObjects.drawCounter,
        .crywolf = &world.Crywolf(),
        .crywolfWeather = &world.States().weather.crywolf,
        .crywolfObjects = &world.States().crywolfObjects,
        .time = &world.Time(),
        .sampledSprites = &world.States().worldObjects.sampledSprites};
}

Actors::Drawing::GameCharacterPass CharacterPassOf(GameFrame& frame,
                                                   const Actors::Drawing::ItemDrawContext& itemContext,
                                                   std::optional<std::string>& poseFailure)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    Kernel::WorldState& world = *frame.context.world;
    return Actors::Drawing::GameCharacterPass{
        .dynamicLighting = &FrameLighting(frame),
        .clothWorld = &FrameCloth(frame),
        .frameClock = canvas.frameClock,
        .originalFrames = frame.drawFrames,
        // 0x510d00 outlines the chosen ones the previous draw's picking left (0x59ec80 runs after the characters):
        // 0x6c8e30 and 0x6c8e2c.
        .hovered = world.SelectedTargets()[2],
        .targeted = world.SelectedTargets()[1],
        .cloths = world.ActorCloths(),
        .sprites = &FrameSpritesForDraw(frame),
        .poseCarry = &FramePoseCarry(frame),
        .joints = FrameTail(frame).joints,
        .particles = &FrameParticles(frame),
        .effects = &FrameEffects(frame),
        .itemContext = &itemContext,
        .pace = OriginalFramePaceOf(frame.context),
        .onPose =
            [&frame, &poseFailure](std::uint16_t model, std::span<const Math::BoneTransform> bones,
                                   const Models::ObjectTransform& transform, bool translated)
        {
            const auto published = Actors::Drawing::PublishPoseRaw(FramePoseCarry(frame), *frame.models, model, bones,
                                                                   transform, translated);
            if (!published.HasValue() && !poseFailure)
                poseFailure = published.Error();
        },
        .publishProjectedPose = true,
        .pickingBoxes = frame.projectingFrame ? std::span(frame.projection->actorPickingBoxes)
                                              : std::span<Actors::ActorPickingBox>{},
        .poseBones = [&frame](std::uint16_t)
        { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
        .worldModels = frame.worldModelsMap ? &frame.worldModels : nullptr,
        .polygon = &frame.drawPolygon,
        .fixedHeight = CameraState(frame).fixedHeight,
        .terrain = &MapTerrain(frame),
        .guildMarks = &frame.guildMarks,
        .kalima = FrameKalima(frame),
        .cameraShake = frame.projectingFrame ? &frame.projection->cameraShake : &CameraInputState(frame).shake,
        .faunaModels = &LoadedFaunaModels(frame),
        .drawBuffers = &frame.characterBuffers,
        .hooks = &frame.characterDrawHooks,
        .effectSpawner = &frame.effectSpawner};
}

// 0x510d00 with the frame's trapezoid and copies; without the models, only the picking boxes and the doors.
Core::Expected<void, std::string> DrawTheCharacterPass(GameFrame& frame)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const int frames = frame.drawFrames;
    Kernel::WorldState& world = *frame.context.world;
    if (frame.models == nullptr)
    {
        return Actors::Drawing::DrawGameCharacters(
            world.Actors(), world.HeroIndex(), MapTerrain(frame).attributes->cells, &world.CastleFlags(),
            frame.projectingFrame ? std::span(frame.projection->actorPickingBoxes)
                                  : std::span<Actors::ActorPickingBox>{});
    }
    std::optional<std::string> poseFailure;
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;
    FillTheItemContexts(frame, special, itemContext, canvas.frameClock, frames);
    const auto drawn = Actors::Drawing::DrawGameCharacters(canvas.models, *frame.models, world,
                                                           CharacterPassOf(frame, itemContext, poseFailure));
    if (poseFailure)
        return Core::Unexpected(*poseFailure);
    return drawn;
}
} // namespace

StageResult SetTheCastleSiegeFog(GameFrame& frame)
{
    // 0x63741d..0x637490: on 30, with the hero in MapScripts::CastleSiege::InTheCastleSiegeFog's rectangle (Q-C334),
    // 0x42b0a0 turns on the black fog (GL_LINEAR from 2000 to 2700) for the rest of the pass, also the eye pass of the
    // sprites and the particles; outside, glDisable(GL_FOG), which leaves 0x620db0's (Begin).
    frame.canvas->models.SetFog(HeroInTheCastleSiegeFog(*frame.context.world) ? std::optional(CastleSiegeFog)
                                                                              : std::nullopt);
    return FrameFlow::Next;
}

StageResult CastTheMouseRay(GameFrame& frame)
{
    const Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x6374aa: 0x620480(x, y, &0x7d366c0, 1) with the mouse at 640 × 480 (0x7d3682c and 0x7d36828), which goes back to
    // the screen pixels in integers (0x620486..0x6204b0).
    const Ui::Point mouse = Ui::MouseInReferenceUnits(DrawInputOf(frame), canvas.screen);
    const auto pixelX = Render::PixelsFromReferenceX(static_cast<std::uint32_t>(mouse.x), canvas.screen);
    const auto pixelY = Render::PixelsFromReferenceY(static_cast<std::uint32_t>(mouse.y), canvas.screen);
    const auto [origin, end] = frame.drawPass.RayThrough(static_cast<float>(pixelX), static_cast<float>(pixelY));
    frame.mouseRay = Terrain::TerrainPickingSegment{.origin = origin, .end = end};
    return FrameFlow::Next;
}

StageResult DrawTheTerrainPass(GameFrame& frame)
{
    // 0x6374b2..0x6374c2: 0x437850() looks at the Kalima world (0x723c48), which MuRet does not create (MapLoad stops
    // on those maps): it is false. Map 10 does not draw the terrain.
    if (FrameKalima(frame) != nullptr || frame.context.world->CurrentMap() == WithoutTerrainMap)
        return FrameFlow::Next;
    const Terrain::TerrainView view = DrawnTerrainViewOf(frame);
    // 0x5fc26b..0x5fc2c0: the water shift with the frame's clock; 0x5fc2de: 0x5fc190(0) with 0x7d0d31c at 0, the
    // range's cells that pass the trapezoid.
    frame.water.offset = Terrain::WaterOffsetAt(frame.canvas->frameClock, view.map);
    if (auto cells = DrawTheTerrainCells(frame, view); !cells.HasValue())
        return Core::Unexpected(cells.Error());
    if (auto grass = DrawTheGrass(frame, view); !grass.HasValue())
        return Core::Unexpected(grass.Error());
    return Then(DrawTheGroundMarks(frame));
}

StageResult DrawTheObjects(GameFrame& frame)
{
    const Maps::MapId map = frame.context.world->CurrentMap();
    // 0x6374ce: 0x6046a0, the .obj objects per sector.
    const bool knownObjects = HasTheObjectCases(map);
    if (!knownObjects &&
        std::ranges::any_of(FrameObjects(frame), [](const Kernel::WorldObject& object) { return object.alive; }))
        return Core::Unexpected("0x6374ce: los objetos del " + MapText(map) +
                                " (0x6046a0 → 0x602e90, 0x602ed0) no están portados: MuRet tiene los del 0 al 4, "
                                "los del 6 al 23, los del 30, los del 31, los del 33, los del 34 y los de Kalima");
    if (auto loaded = LoadTheObjectModels(frame, map); !loaded.HasValue())
        return Core::Unexpected(loaded.Error());
    if (!knownObjects)
        return FrameFlow::Next;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    if (auto objects =
            WorldObjects::DrawGameWorldObjects(canvas.models, frame.worldModels, FrameObjects(frame), frame.drawPolygon,
                                               &FrameLighting(frame), canvas.frameClock, ObjectPassOf(frame));
        !objects.HasValue())
        return Core::Unexpected(objects.Error() + ", en el " + MapText(map));
    return FrameFlow::Next;
}

StageResult DrawTheGroundEffects(GameFrame& frame)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Maps::MapId map = frame.context.world->CurrentMap();
    // 0x6374d3: 0x52dc20, the ground effects, on 0x518cf0's table (WorldMap's).
    if (auto ground = frame.groundEffects.Draw(
            canvas.models, FrameEffects(frame).Effects(),
            Effects::GroundEffectResources{.heights = *MapTerrain(frame).heights,
                                           .random = FrameCloth(frame).random,
                                           .worldClock = FrameMillisecondsOf(canvas),
                                           .map = static_cast<std::uint8_t>(map),
                                           .kalima = FrameKalima(frame),
                                           .ownerPosition = Effects::ActorPositionOf(*frame.context.world),
                                           .time = &frame.context.world->Time()},
            frame.drawFrames > 0);
        !ground.HasValue())
        return Core::Unexpected(ground.Error() + ", en el " + MapText(map));
    return FrameFlow::Next;
}

StageResult DrawTheBirds(GameFrame& frame)
{
    // 0x6374d8: 0x446b60, the birds (0x7d2dca8, 40 slots), which 0x446120 creates and moves from the step (0x6370ea);
    // 0x6070a0 on the map load and 0x4455c0 turn them off.
    Fauna::FaunaDrawContext fauna = FaunaDrawContextOf(frame);
    return Then(Fauna::DrawGameBirds(frame.canvas->models, fauna));
}

StageResult DrawTheCharacters(GameFrame& frame)
{
    // 0x6374dd: 0x510d00, the characters, and at the end 0x42da60 with the TerrainWall.
    if (auto characters = DrawTheCharacterPass(frame); !characters.HasValue())
        return Core::Unexpected(characters.Error() + ", en el " + MapText(frame.context.world->CurrentMap()));
    return FrameFlow::Next;
}

StageResult LiftTheCastleSiegeFog(GameFrame& frame)
{
    // 0x6375ea..0x63763c: after the effects and before the 2D (0x6219b0), with the hero still in the rectangle,
    // 0x42b0f0 turns the fog off. If it left during the draw, it stays on until the following 0x620db0 (Q-C390).
    if (HeroInTheCastleSiegeFog(*frame.context.world))
        frame.canvas->models.SetFog(std::nullopt);
    return FrameFlow::Next;
}

} // namespace Client::Scenes
