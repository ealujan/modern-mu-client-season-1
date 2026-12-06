#include "Events/EventsState.h"
#include "Scenes/GameScene.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameStages.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Kernel/ObjectPass.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/ItemDrawResources.h"
#include "Session/ItemCreators.h"
#include "Terrain/ITerrainAttributeQuerySource.h"
#include "Terrain/TerrainAttributeQuery.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Kernel/KalimaWater.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Render/Billboard.h"
#include "Math/OriginalRotation.h"
#include "Render/Pass3D.h"
#include "Math/HalfLifeMath.h"
#include "Models/Skinning.h"
#include "Effects/ModelEffects.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Fauna/FaunaDrawing.h"
#include "Kernel/DrawTailState.h"
#include "Scenes/GameDrawTail.h"
#include "Items/FloorItemDrawContext.h"
#include "Effects/GameModelEffectDrawing.h"
#include "MapScripts/Kalima/KalimaObjectServices.h"
#include "Effects/RibbonDrawing.h"
#include "Combat/DamageNumberDrawing.h"
#include "Joints/JointDrawing.h"
#include "Effects/GameParticles.h"
#include "Kernel/GameProjection.h"
#include "Scenes/GameTailPasses.h"
#include "Pets/HelperTable.h"
#include "Render/Frame/SceneCanvas.h"
#include "Kernel/SceneId.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Weather/WeatherState.h"
#include "Kernel/WorldState.h"
#include "Particles/SpriteDrawing.h"
#include "Ui/GameUiState.h"
#include "Terrain/WorldTerrain.h"
#include "Particles/Sprites.h"

#include <chrono>
#include <algorithm>
#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <ratio>
#include <string>
#include <span>

namespace Client::Scenes
{
namespace
{
class TailAttributeQuery final : public Terrain::ITerrainAttributeQuerySource
{
public:
    explicit TailAttributeQuery(const Data::Terrain::TerrainAttributes& attributes) : m_attributes(attributes) {}
    float ReadScale() override
    {
        return Terrain::TerrainAttributeQueryScale;
    }
    const Data::Terrain::TerrainAttributes& Attributes() override
    {
        return m_attributes;
    }

private:
    const Data::Terrain::TerrainAttributes& m_attributes;
};

// What 0x52d620 draws the model effects with in the tail: the frame's pose buffer, light, copies and 0x60b3d0's
// contexts, the attribute query and Kalima's pass.
Effects::ModelEffectDrawResources ModelEffectResourcesOf(GameFrame& frame, float clock,
                                                         Terrain::ITerrainAttributeQuerySource& attributes,
                                                         const Kernel::GameObjectPass& kalimaPass,
                                                         const Actors::Drawing::ItemDrawContext& itemContext)
{
    Effects::ModelEffectDrawResources effectResources{*MapTerrain(frame).heights, clock};
    effectResources.onPose = [&frame](const Actors::Drawing::DrawnObject& object)
    { return Actors::Drawing::PublishPose(FramePoseCarry(frame), frame.worldModels, object, true); };
    effectResources.onUntranslatedPose = [&frame](const Actors::Drawing::DrawnObject& object)
    { return Actors::Drawing::PublishPose(FramePoseCarry(frame), frame.worldModels, object, false); };
    effectResources.posedMeshes = [&frame]()
    { return std::span<const Models::SkinnedMesh>(FramePoseCarry(frame).meshes); };
    effectResources.sprites = &FrameSpritesForDraw(frame);
    effectResources.dynamicLighting = &FrameLighting(frame);
    effectResources.attributes = &attributes;
    effectResources.siegeActive = frame.context.world->CastleFlags().siegeActive;
    effectResources.random = &FrameCloth(frame).random;
    effectResources.itemContext = &itemContext;
    effectResources.kalimaPass = &kalimaPass;
    effectResources.kalimaTail = &MapScripts::Kalima::DrawKalimaObjectTail;
    effectResources.heroByte1a1 = frame.context.world->Hero().byte1a1;
    effectResources.originalFrame = frame.drawFrames > 0;
    effectResources.effects = &FrameEffects(frame);
    effectResources.particles = &FrameParticles(frame);
    effectResources.effectSpawner = &frame.effectSpawner;
    effectResources.posedBones = [&frame]()
    { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); };
    effectResources.time = &frame.context.world->Time();
    return effectResources;
}
} // namespace

Fauna::FaunaDrawContext FaunaDrawContextOf(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    return Fauna::FaunaDrawContext{world.Fauna(),
                                   LoadedFaunaModels(frame),
                                   MapTerrain(frame),
                                   FrameLighting(frame),
                                   frame.drawPolygon,
                                   FrameCloth(frame),
                                   FrameSpritesForDraw(frame),
                                   FramePoseCarry(frame),
                                   world.CurrentMap(),
                                   world.States().events.storm,
                                   frame.canvas->frameClock,
                                   &FrameParticles(frame),
                                   frame.drawFrames > 0,
                                   CameraState(frame).fixedHeight,
                                   true,
                                   &world.Time()};
}

void FillTheItemContexts(GameFrame& frame, Actors::Drawing::ItemSpecialDrawContext& special,
                         Actors::Drawing::ItemDrawContext& item, Core::Duration frameClock, int frames)
{
    const Actors::Drawing::ItemDrawResources itemResources{.frameClock = frameClock,
                                                           .random = FrameCloth(frame).random,
                                                           .itemRender = FrameItemRender(frame),
                                                           .sprites = FrameSpritesForDraw(frame),
                                                           .poseCarry = FramePoseCarry(frame),
                                                           .modelState = FrameModelState(frame),
                                                           .joints = FrameTail(frame).joints,
                                                           .effects = FrameEffects(frame),
                                                           .map = frame.context.world->CurrentMap(),
                                                           .originalFrame = frames > 0,
                                                           .glowDetail = frame.context.world->GameUi().glowDetail,
                                                           .time = &frame.context.world->Time()};
    Actors::Drawing::FillItemDrawContexts(special, item, itemResources);
    Session::FillItemCreators(item, itemResources);
}

StageResult DrawTheFloorItems(GameFrame& frame)
{
    // 0x6374e2..0x6374ed: 0x5fc260(1) only with 0x77f3b18, the editor mode, which nobody turns on. 0x6374f5: with
    // 0x7d36899 at 0 (nobody writes it), 0x608a00, the floor items.
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    Kernel::GameDrawTailState& tail = FrameTail(frame);
    auto& itemState = FrameItemRender(frame);
    const auto projection = Kernel::MakeGameProjection(frame.drawPass, frame.drawnCamera.fieldOfView);
    if (!projection.HasValue())
        return Core::Unexpected(projection.Error());
    if (std::ranges::none_of(tail.floorItems, [](const Kernel::FloorItemState& item) { return item.alive; }))
        return FrameFlow::Next;
    if (frame.models == nullptr)
        return Core::Unexpected(std::string("0x608a98: faltan los modelos globales del piso"));
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;
    FillTheItemContexts(frame, special, itemContext, canvas.frameClock, frame.drawFrames);
    Items::FloorItemDrawContext floor{canvas.models, *frame.models, frame.frustum};
    floor.lighting = &FrameLighting(frame);
    floor.frameClock = canvas.frameClock;
    floor.map = frame.context.world->CurrentMap();
    floor.project = [&](const glm::vec3& point) { return Kernel::ProjectGamePoint(projection.Value(), point); };
    floor.onPose = [&](const Actors::Drawing::DrawnObject& object)
    { return Actors::Drawing::PublishFloorPose(FramePoseCarry(frame), *frame.models, object); };
    floor.posedMeshes = [&]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry(frame).meshes); };
    floor.onSkin = [&](const Actors::Drawing::DrawnObject& object)
    { return Actors::Drawing::TransformPose(FramePoseCarry(frame), *frame.models, object); };
    if (itemState.initialized)
        floor.randomTable = itemState.floorAngles;
    floor.worldClock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
    floor.waterHeight = [&](float x, float y) -> Core::Expected<float, std::string>
    {
        const auto* kalima = FrameKalima(frame);
        if (kalima == nullptr)
            return Core::Unexpected(std::string("0x4378e0: falta el dueño del agua del piso"));
        const auto height = kalima->Height(x, y);
        if (!height)
            return Core::Unexpected(std::string("0x4378e0: la posición del piso excede la altura Kalima"));
        return *height;
    };
    floor.itemContext = &itemContext;
    return Then(DrawFloorItems(tail.floorItems, floor));
}

StageResult DrawTheFish(GameFrame& frame)
{
    // 0x637503: 0x446f00, the fish, with their shadow.
    Fauna::FaunaDrawContext fauna = FaunaDrawContextOf(frame);
    return Then(Fauna::DrawGameFish(frame.canvas->models, fauna));
}

StageResult DrawTheHelpers(GameFrame& frame)
{
    // 0x637508: 0x4453b0, the helpers and the dark horse.
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const float clock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
    return Then(Pets::DrawHelpers(
        {canvas.models, frame.worldModels, *frame.context.world, FrameCloth(frame).random, canvas.frameClock, 0,
         frame.drawFrames > 0, [&](const Actors::Drawing::DrawnObject& object)
         { return Actors::Drawing::PublishPose(FramePoseCarry(frame), frame.worldModels, object, true); }, true,
         [&]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry(frame).meshes); }, Kernel::SceneId::Game,
         &FrameLighting(frame), &FrameSpritesForDraw(frame), clock, &FrameEffects(frame), &FrameParticles(frame),
         // timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the draw clock in ms.
         [systemTime = static_cast<std::uint32_t>(
              std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count())]()
         { return systemTime; },
         [&]() { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
         &frame.context.states->camera.trapezoid}));
}

namespace
{
struct EyePassDraw
{
    GameFrame& frame;
    Render::Frame::SceneCanvas& canvas;
    const Render::Pass3D& pass;
    int frames;
    Kernel::WorldState& world;
    Session::RuntimeStates& runtime;
    Kernel::GameDrawTailState& tail;
    float clock;
    const Math::OriginalMatrix& view;
    const Joints::JointDrawResources& jointResources;
    const Effects::ModelEffectDrawResources& effectResources;
    std::span<Effects::ModelEffect> effects;
};

void MarkTheSpritesSeen(GameFrame& frame, int frames, std::uint8_t mode)
{
    // Replay keeps the sample from before the first eye. The second 0x549510 does not overwrite it: mode 1 keeps
    // sprites and mode 2 consumes that same table plus the ones emitted between passes.
    if (mode != 2)
    {
        if (frames > 0)
        {
            frame.spriteReplay = FrameSpritesForDraw(frame);
            frame.spriteReplayValid = true;
        }
        else if (frame.spriteReplayValid)
        {
            FrameSpritesForDraw(frame) = frame.spriteReplay;
        }
    }
    FrameSpritesForDraw(frame).MarkSeen();
}

Core::Expected<void, std::string> DrawTheTailStage(const EyePassDraw& draw, GameTailStage stage, std::uint8_t mode)
{
    GameFrame& frame = draw.frame;
    Render::Frame::SceneCanvas& canvas = draw.canvas;
    switch (stage)
    {
    case GameTailStage::WorldLeaves:
    case GameTailStage::EyeLeaves:
        // 0x5307b2: the 34's 0x66 is drawn only with the Crywolf weather at 1.
        return DrawGameLeaves(canvas.models, draw.world.Leaves(), draw.world.CurrentMap(), draw.view,
                              draw.runtime.weather.crywolf);
    case GameTailStage::Joints:
        return Joints::DrawJoints(canvas.models, draw.tail.joints, mode, draw.jointResources);
    case GameTailStage::ModelEffects:
        return Effects::DrawGameModelEffects(canvas.models, frame.worldModels, draw.effects, frame.frustum,
                                             &FrameLighting(frame), canvas.frameClock, 0, draw.effectResources, mode);
    case GameTailStage::Ribbons:
        return Effects::DrawRibbons(canvas.models, draw.tail.ribbons);
    case GameTailStage::MarkSpritesSeen:
        MarkTheSpritesSeen(frame, draw.frames, mode);
        return {};
    case GameTailStage::BeginEye:
    case GameTailStage::BeginWorld:
        BeginGameTailPass(canvas.models, draw.pass, stage == GameTailStage::BeginEye, canvas.flushModels);
        return {};
    case GameTailStage::Sprites:
        Particles::DrawFrameSprites(canvas.models, FrameSpritesForDraw(frame), frame.worldModels, draw.view, mode);
        return {};
    case GameTailStage::Particles:
        return Effects::DrawGameParticles(canvas.models, FrameParticles(frame), frame.worldModels, draw.view,
                                          draw.clock, mode);
    case GameTailStage::Damage:
        return Combat::DrawDamage(canvas.models, draw.tail.damage, mode, draw.view);
    case GameTailStage::KalimaWater:
        return DrawKalimaWater(frame, canvas);
    }
    return Core::Unexpected(std::string("0x63750d: etapa de cola desconocida"));
}
} // namespace

StageResult RunTheEyePasses(GameFrame& frame)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Render::Pass3D& pass = frame.drawPass;
    const int frames = frame.drawFrames;
    Kernel::WorldState& world = *frame.context.world;
    Kernel::GameDrawTailState& tail = FrameTail(frame);
    const float clock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;
    FillTheItemContexts(frame, special, itemContext, canvas.frameClock, frames);
    const auto view = Render::ViewRows(pass.view);
    const Joints::JointDrawResources jointResources{FrameCloth(frame).random, FrameSpritesForDraw(frame), frames > 0,
                                                    clock, &world.Time()};
    TailAttributeQuery attributes(*MapTerrain(frame).attributes);
    const Kernel::GameObjectPass kalimaPass{.map = static_cast<std::uint8_t>(world.CurrentMap()),
                                            .originalFrame = false,
                                            .worldClock = clock,
                                            .retainedPose = &FramePoseCarry(frame),
                                            .waterTextureFrame = FrameCloth(frame).waterTextureFrame,
                                            .kalima = FrameKalima(frame)};
    Effects::ModelEffectDrawResources effectResources =
        ModelEffectResourcesOf(frame, clock, attributes, kalimaPass, itemContext);
    const EyePassDraw draw{.frame = frame,
                           .canvas = canvas,
                           .pass = pass,
                           .frames = frames,
                           .world = world,
                           .runtime = world.States(),
                           .tail = tail,
                           .clock = clock,
                           .view = view,
                           .jointResources = jointResources,
                           .effectResources = effectResources,
                           .effects = FrameEffects(frame).Effects()};
    const GameTailPassCallbacks callbacks{
        [&draw](GameTailStage stage, std::uint8_t mode) { return DrawTheTailStage(draw, stage, mode); },
        [&]() -> Core::Expected<bool, std::string> { return FrameKalima(frame) != nullptr; }};
    return Then(RunGameTailPasses(world.CurrentMap(), world.HeroCellLayer(), callbacks));
}

Core::Expected<void, std::string> DrawKalimaWater(GameFrame& frame, Render::Frame::SceneCanvas& canvas)
{
    auto* kalima = FrameKalima(frame);
    if (kalima == nullptr)
        return {}; // 0x4378a0, no owner: the wrapper does not enter 0x41cca0/0x41cf00.
    const float time = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
    Kernel::KalimaFrameContext context{FrameCloth(frame).logicSteps, time, 0, 0, FrameCloth(frame).random};
    context.readHeroX = [&]() -> Core::Expected<std::int32_t, std::string> { return ReadFrameHeroCell(frame, true); };
    context.readHeroY = [&]() -> Core::Expected<std::int32_t, std::string> { return ReadFrameHeroCell(frame, false); };
    if (auto updated = kalima->Update(context); !updated.HasValue())
        return updated;
    // 0x41cf00 caller: arguments pushed Y and then X, each in its own logical access.
    const auto y = ReadFrameHeroCell(frame, false);
    const auto x = ReadFrameHeroCell(frame, true);
    return kalima->Draw(canvas.models, x, y);
}
} // namespace Client::Scenes
