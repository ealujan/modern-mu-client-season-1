#include "Scenes/GameDrawStages.h"

#include "Render/ScreenLayout.h"
#include "Actors/ActorName.h"
#include "Actors/CharacterStep.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Audio/Playback.h"
#include "Camera/GameCamera.h"
#include "Camera/TerrainPolygonFrame.h"
#include "Core/Expected.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Events/Crywolf/CameraTour.h"
#include "Joints/JointPace.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Maps/MapText.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Pass3D.h"
#include "Render/SceneLamp.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "Scenes/MapMood.h"
#include "Scenes/SceneContext.h"
#include "Session/ModuleStates.h"
#include "Sound/Listener.h"
#include "Terrain/SphereFrustum.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/DynamicWorldLight.h"
#include "Terrain/TerrainLighting.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The game's draw (06, "El dibujo del juego"): its own stages, from the original frames to the world pass, and the
// tables that run them with the world pass's (GameWorldPass.cpp, GameSceneTail.cpp) and the 2D pass's
// (GameInterfacePass.cpp).
namespace Client::Scenes
{
namespace
{
// 0x635b3d and 0x63726f: on map 6 the camera and the trapezoid point compare the hero's name.
constexpr Maps::MapId NamedCameraMap = Maps::ArenaMap;
// 0x6372e0..0x6372f1: the point of the "webzen" branch (0x45c80000 and 0x4670a000) with the hero's z.
constexpr float SpectatorTargetX = 6400.0f;
constexpr float SpectatorTargetY = 15400.0f;
// 0x635c54..0x635d7f: the hero's server cell through the protection table, Y (+0x420) and then X (+0x41c), each in
// an access that closes (0x412890), and the attribute of 0x5f8290(X, Y).
std::uint8_t HeroCellAttribute(Kernel::ActorState& hero, const Data::Terrain::TerrainAttributes& attributes,
                               Crt::CrtRandom& random)
{
    const Actors::LogicalCell cell = Actors::ReadLogicalCell(hero, random);
    // 0x635f14..0x635fe3: the word of 0x7d0d348, whose low byte the camera looks at.
    return static_cast<std::uint8_t>(attributes.cells[Data::Terrain::CellIndex(cell.x, cell.y)]);
}

Render::Camera3D CameraOfTheFrame(GameFrame& frame, Render::Frame::SceneCanvas& canvas)
{
    Kernel::WorldState& world = *frame.context.world;
    Kernel::ActorState& hero = world.Hero();
    Camera::GameCameraInput& input = CameraInputState(frame);
    // What 0x635ae0 reads from the globals: the published hero (0x743a170), the world (0x6c9dd0) and the world clock
    // (0x5767b88, in ms, for map 5).
    input.hero = hero.position;
    input.map = static_cast<std::uint8_t>(world.CurrentMap());
    input.scene = Terrain::CullingScene::Game;
    // 0x635b3d: the hero's name, with 0x576960 (Q-C152).
    input.webzen = Actors::ActorNameContains(hero, "webzen");
    input.time = &world.Time();
    input.worldTime =
        static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count());
    // 0x635ead and 0x637324: 0x4033d0 on [0x6e5904] and, if true, 0x4034b0. Nothing between the camera and the world
    // center touches the tour: both read it the same.
    const Kernel::CameraTour& tour = world.CameraTour();
    input.tour = Events::Crywolf::CameraTourRunning(tour)
                     ? std::optional(Camera::GameCameraTour{tour.position, tour.level})
                     : std::nullopt;
    // 0x635b3d..0x635b9e: the map 6 branch with "webzen" reads neither the hero's cell (nor its rand() calls) nor the
    // tour.
    if (!(Maps::MapId{input.map} == NamedCameraMap && input.webzen))
    {
        input.cellAttribute = HeroCellAttribute(hero, *MapTerrain(frame).attributes, frame.context.cloth->random);
        // 0x635ec0: with the tour running, the hero's z at 300; it stays so for the rest of the frame (the hero's draw)
        // until a step writes it again.
        if (input.tour)
            input.hero.z = hero.position.z = Camera::CameraTourHeroHeight;
    }
    return Camera::StepGameCamera(CameraState(frame), input);
}

// 0x620db0(0, 0, w, 432). On an anchored screen (ADR 0031) the world fills the width and goes on to the screen's
// bottom, under the windows and the bar, with the picture of the top rows unchanged.
Render::Pass3D WorldPassOf(const Render::Frame::SceneCanvas& canvas, std::int32_t worldWidth,
                           const Render::Camera3D& camera)
{
    const Render::ScreenLayout layout = canvas.Layout();
    const Render::ViewportRect rect{0, 0, worldWidth, GameWorldViewport.height};
    return Render::MakePass3D(canvas.screen, layout.WorldViewport(rect), layout.WorldExtensionBelow(rect), camera);
}

Core::Expected<Terrain::TerrainPolygon, std::string> PolygonOfTheFrame(GameFrame& frame, const Render::Camera3D& camera,
                                                                       const glm::vec3& target, std::int32_t worldWidth)
{
    Terrain::TerrainPolygonInput input;
    input.scene = static_cast<std::int32_t>(Terrain::CullingScene::Game);
    input.map = frame.context.world->CurrentMap();
    input.translation = target;
    // The map 30 selector, like TerrainPolygonOf.
    input.objectPosition = glm::vec2(target.x, target.y);
    input.cameraYaw = camera.angles.z;
    input.worldWidth = worldWidth;
    // 0x5fb570: the two searches for the map 6 name, the measures' and the turn's.
    input.webzenProfile = input.webzenYaw = CameraInputState(frame).webzen;
    // The requested level (0x7d3a0ec), the D (0x7d36ba4) and the goal (0x6d5ee0) the frame's camera left.
    return Camera::StepTheTerrainPolygon(frame.context.states->camera, input, CameraState(frame));
}

// 0x4eb620: the next step starts an original frame.
StageResult StartTheFrame(GameFrame& frame)
{
    frame.frameStarts = true;
    return FrameFlow::Next;
}

StageResult CheckTheLoadedMap(GameFrame& frame)
{
    const Terrain::WorldTerrain& terrain = MapTerrain(frame);
    if (!terrain.mapping || !terrain.heights || !terrain.attributes || !terrain.lighting)
        return Core::Unexpected("0x6371a0: el " + Maps::MapText(frame.context.world->CurrentMap()) +
                                " no está cargado (0x61a560)");
    return Then(UploadTheTiles(frame, static_cast<std::uint8_t>(frame.context.world->CurrentMap())));
}

StageResult PlaceTheCamera(GameFrame& frame)
{
    // 0x63723a: 0x7d368a0, 0x620db0's fog, at 0: Begin turns it off on each pass (ModelBatch::Begin).
    frame.drawnCamera = CameraOfTheFrame(frame, *frame.canvas);
    frame.screen = frame.canvas->screen;
    return FrameFlow::Next;
}

StageResult CutTheTrapezoid(GameFrame& frame)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Render::Camera3D& camera = frame.drawnCamera;
    // 0x63726f..0x637337: on map 6 with "webzen" in the name (0x576960; the "webzen2" search changes nothing, Q-C152),
    // the fixed point (6400, 15400) with the hero's z; otherwise, 0x44dc60's and, with the camera tour running
    // (0x637324, 0x4033d0), its position (0x4034b0), like this frame's camera.
    const Camera::GameCameraInput& cameraInput = CameraInputState(frame);
    const glm::vec3 target = frame.context.world->CurrentMap() == NamedCameraMap && cameraInput.webzen
                                 ? glm::vec3(SpectatorTargetX, SpectatorTargetY, cameraInput.hero.z)
                                 : Camera::FollowedPointOf(cameraInput);
    // 0x63733e: 0x5bb8d0, the world width, with the frame's rand() calls (the trade and shop queries with the inventory
    // open): 640 without windows, 450 with one and 260 with two.
    const std::int32_t worldWidth = Ui::PanelRegistry(*frame.context.world, FrameCloth(frame).random).WorldWidth();
    // 0x63734d: the 0x620db0(0, 0, w, 48) pass does not draw; its modelview is the world pass's.
    const Render::Pass3D worldPass = WorldPassOf(canvas, worldWidth, camera);
    // ADR 0037, MuRet's: the player hears from the point the camera follows, facing the camera's way on the ground.
    if (Audio::IPlayback* audio = frame.context.world->AudioPlayback())
        audio->SetListener(target, Sound::ListenerForward(worldPass.view));
    // ADR 0031: the culling widens with the aspect of the world pass's picture; at 4:3 it is w.
    const std::int32_t cullingWidth = Terrain::CullingWidthOf(worldWidth, worldPass, GameWorldViewport.height);
    // 0x637352..0x637366: 0x5fbb00(w · 0.0015625f, &p), the five planes, the block range and the trapezoid; with w at
    // 640, 1. The trapezoid and its level stay in the world's globals, which 0x5fba90 reads on the next step.
    const float widthFactor = Terrain::WidthFactorOf(cullingWidth);
    frame.frustum = Terrain::SphereFrustumOf(worldPass.view, camera, widthFactor);
    frame.terrainRange = Terrain::TerrainRangeOf(worldPass.view, camera, widthFactor);
    DynamicLight(frame).PublishRange(frame.terrainRange);
    auto polygon = PolygonOfTheFrame(frame, camera, target, cullingWidth);
    if (!polygon.HasValue())
        return Core::Unexpected(polygon.Error());
    frame.drawPolygon = polygon.Value();
    return FrameFlow::Next;
}

StageResult DrawTheWorld(GameFrame& frame)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x63738a: 0x5bb8d0 again, with its rand() calls, for the world pass width.
    const std::int32_t passWidth = Ui::PanelRegistry(*frame.context.world, FrameCloth(frame).random).WorldWidth();
    // 0x637391..0x637404: the map's glClearColor, which nobody uses (Q-C143). 0x637410: the world pass,
    // 0x620db0(0, 0, w, 432), with its viewport's aspect.
    frame.drawPass = WorldPassOf(canvas, passWidth, frame.drawnCamera);
    canvas.models.Begin(frame.drawPass);
    auto drawn = RunTheStages(GameWorldPassStages(), frame);
    canvas.flushModels();
    return Then(std::move(drawn));
}

// The lights the frame added to the ground, as lamps a little above it. One that darkens is not a lamp.
std::vector<Render::SceneLamp> LampsOfTheFrame(GameFrame& frame)
{
    constexpr float AboveTheGround = 110.0f;
    constexpr float CellSide = 100.0f;
    const std::function<double(float, float)> ground = TerrainHeightOf(frame);
    std::vector<Render::SceneLamp> lamps;
    if (!ground)
        return lamps;
    for (const Terrain::TerrainLightAdd& light : DynamicLight(frame).Lighting().added)
    {
        const glm::vec3 color(light.color[0], light.color[1], light.color[2]);
        if (std::max({color.r, color.g, color.b}) <= 0.0f)
            continue;
        const float height = static_cast<float>(ground(light.worldX, light.worldY)) + AboveTheGround;
        lamps.push_back({.position = {light.worldX, light.worldY, height},
                         .color = glm::max(color, 0.0f),
                         .reach = static_cast<float>(light.radius) * CellSide});
    }
    const glm::vec3 eye = frame.drawnCamera.position;
    std::ranges::sort(lamps, {}, [&](const Render::SceneLamp& lamp) { return glm::distance(lamp.position, eye); });
    return lamps;
}

// MuRet's: the world pass is the scene the render scale draws smaller; the picking's and the 2D's draws are the
// interface.
StageResult EndTheScene(GameFrame& frame)
{
    frame.canvas->lamps = LampsOfTheFrame(frame);
    frame.canvas->mood = MapMoodOf(frame.context.world->CurrentMap());
    frame.canvas->endScene();
    return FrameFlow::Next;
}

// ADR 0030: the joints an actor's draw makes (Joints/JointPace.h).
template <StageResult (*Draw)(GameFrame&)> StageResult MakingJoints(GameFrame& frame)
{
    return Joints::DrawMakingJoints(FrameTail(frame).joints, [&frame] { return Draw(frame); });
}

// 0x63723a..0x6376eb, in 06's order.
constexpr std::array<FrameStage<GameFrame>, 9> DrawStages{{
    {"frame start", 0, &StartTheFrame},
    {"map loaded", 0, &CheckTheLoadedMap},
    {"camera", 0x637241, &PlaceTheCamera},
    {"trapezoid", 0x637366, &CutTheTrapezoid},
    {"world pass", 0x637410, &DrawTheWorld},
    {"scene end", 0, &EndTheScene},
    {"picking", 0x637641, &PickInTheFrame},
    {"map banner", 0, &CheckTheMapBanner},
    {"2D", 0x637646, &DrawThe2D},
}};

// 0x63741d..0x63763c, in 06's order.
constexpr std::array<FrameStage<GameFrame>, 12> WorldPassStages{{
    {"castle siege fog", 0x63741d, &SetTheCastleSiegeFog},
    {"mouse ray", 0x6374aa, &CastTheMouseRay},
    {"terrain", 0x6374c6, &DrawTheTerrainPass},
    {"objects", 0x6374ce, &DrawTheObjects},
    {"ground effects", 0x6374d3, &DrawTheGroundEffects},
    {"birds", 0x6374d8, &DrawTheBirds},
    {"characters", 0x6374dd, &MakingJoints<&DrawTheCharacters>},
    {"floor items", 0x6374fe, &MakingJoints<&DrawTheFloorItems>},
    {"fish", 0x637503, &DrawTheFish},
    {"helpers", 0x637508, &MakingJoints<&DrawTheHelpers>},
    {"tail", 0x63750d, &RunTheEyePasses},
    {"castle siege fog off", 0x6375ea, &LiftTheCastleSiegeFog},
}};
} // namespace

std::span<const FrameStage<GameFrame>> GameDrawStages()
{
    return DrawStages;
}

std::span<const FrameStage<GameFrame>> GameWorldPassStages()
{
    return WorldPassStages;
}
} // namespace Client::Scenes
