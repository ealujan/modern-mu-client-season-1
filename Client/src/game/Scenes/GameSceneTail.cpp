#include "Events/EventsState.h"
#include "Scenes/GameScene.h"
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
#include "Kernel/WorldRuntime.h"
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
} // namespace

Core::Expected<void, std::string> GameScene::DrawTheBirds(Render::Frame::SceneCanvas& canvas,
                                                          const Terrain::TerrainPolygon& polygon, int frames)
{
    Kernel::WorldState& world = *m_context.world;
    Fauna::FaunaDrawContext context{world.Fauna(),
                                    LoadedFaunaModels(),
                                    MapTerrain(),
                                    FrameLighting(),
                                    polygon,
                                    FrameCloth(),
                                    FrameSpritesForDraw(),
                                    FramePoseCarry(),
                                    world.Runtime().map,
                                    world.Runtime().events.storm,
                                    canvas.frameClock,
                                    &FrameParticles(),
                                    frames > 0,
                                    CameraState().fixedHeight,
                                    true};
    return Fauna::DrawGameBirds(canvas.models, context);
}

void GameScene::FillTheItemContexts(Actors::Drawing::ItemSpecialDrawContext& special,
                                    Actors::Drawing::ItemDrawContext& item, Core::Duration frameClock, int frames)
{
    const Actors::Drawing::ItemDrawResources itemResources{.frameClock = frameClock,
                                                           .random = FrameCloth().random,
                                                           .itemRender = FrameItemRender(),
                                                           .sprites = FrameSpritesForDraw(),
                                                           .poseCarry = FramePoseCarry(),
                                                           .modelState = FrameModelState(),
                                                           .joints = FrameTail().joints,
                                                           .effects = FrameEffects(),
                                                           .map = m_context.world->Runtime().map,
                                                           .originalFrame = frames > 0,
                                                           .glowDetail = m_context.world->Runtime().ui.glowDetail};
    Actors::Drawing::FillItemDrawContexts(special, item, itemResources);
    Session::FillItemCreators(item, itemResources);
}

Core::Expected<void, std::string> GameScene::DrawTheTail(Render::Frame::SceneCanvas& canvas, const Render::Pass3D& pass,
                                                         const Terrain::TerrainPolygon& polygon, int frames)
{
    Kernel::WorldState& world = *m_context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::GameDrawTailState& tail = FrameTail();
    auto& itemState = FrameItemRender();
    const float clock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
    const auto projection = Kernel::MakeGameProjection(pass, m_drawnCamera.fieldOfView);
    if (!projection.HasValue())
        return Core::Unexpected(projection.Error());
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;
    FillTheItemContexts(special, itemContext, canvas.frameClock, frames);
    if (std::ranges::any_of(tail.floorItems, [](const Kernel::FloorItemState& item) { return item.alive; }))
    {
        if (m_models == nullptr)
            return Core::Unexpected(std::string("0x608a98: faltan los modelos globales del piso"));
        Items::FloorItemDrawContext floor{canvas.models, *m_models, m_frustum};
        floor.lighting = &FrameLighting();
        floor.frameClock = canvas.frameClock;
        floor.map = runtime.map;
        floor.project = [&](const glm::vec3& point) { return Kernel::ProjectGamePoint(projection.Value(), point); };
        floor.onPose = [&](const Actors::Drawing::DrawnObject& object)
        { return Actors::Drawing::PublishFloorPose(FramePoseCarry(), *m_models, object); };
        floor.posedMeshes = [&]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry().meshes); };
        floor.onSkin = [&](const Actors::Drawing::DrawnObject& object)
        { return Actors::Drawing::TransformPose(FramePoseCarry(), *m_models, object); };
        if (itemState.initialized)
            floor.randomTable = itemState.floorAngles;
        floor.worldClock = clock;
        floor.waterHeight = [&](float x, float y) -> Core::Expected<float, std::string>
        {
            const auto* kalima = FrameKalima();
            if (kalima == nullptr)
                return Core::Unexpected(std::string("0x4378e0: falta el dueño del agua del piso"));
            const auto height = kalima->Height(x, y);
            if (!height)
                return Core::Unexpected(std::string("0x4378e0: la posición del piso excede la altura Kalima"));
            return *height;
        };
        floor.itemContext = &itemContext;
        if (auto result = DrawFloorItems(tail.floorItems, floor); !result.HasValue())
            return result;
    }
    Fauna::FaunaDrawContext fauna{world.Fauna(),
                                  LoadedFaunaModels(),
                                  MapTerrain(),
                                  FrameLighting(),
                                  polygon,
                                  FrameCloth(),
                                  FrameSpritesForDraw(),
                                  FramePoseCarry(),
                                  runtime.map,
                                  runtime.events.storm,
                                  canvas.frameClock,
                                  &FrameParticles(),
                                  frames > 0,
                                  CameraState().fixedHeight,
                                  true};
    if (auto result = Fauna::DrawGameFish(canvas.models, fauna); !result.HasValue())
        return result;
    if (auto result = Pets::DrawHelpers(
            {canvas.models, m_worldModels, world, FrameCloth().random, canvas.frameClock, 0, frames > 0,
             [&](const Actors::Drawing::DrawnObject& object)
             { return Actors::Drawing::PublishPose(FramePoseCarry(), m_worldModels, object, true); }, true,
             [&]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry().meshes); }, Kernel::SceneId::Game,
             &FrameLighting(), &FrameSpritesForDraw(), clock, &FrameEffects(), &FrameParticles(),
             // timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the draw clock in ms.
             [systemTime = static_cast<std::uint32_t>(
                  std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count())]()
             { return systemTime; },
             [&]() { return std::span<const Math::BoneTransform>(FramePoseCarry().bones); },
             &m_context.states->camera.trapezoid});
        !result.HasValue())
        return result;
    const auto view = Render::ViewRows(pass.view);
    const Joints::JointDrawResources jointResources{FrameCloth().random, FrameSpritesForDraw(), frames > 0, clock};
    TailAttributeQuery attributes(*MapTerrain().attributes);
    const Kernel::GameObjectPass kalimaPass{.map = static_cast<std::uint8_t>(runtime.map),
                                            .originalFrame = false,
                                            .worldClock = clock,
                                            .retainedPose = &FramePoseCarry(),
                                            .waterTextureFrame = FrameCloth().waterTextureFrame,
                                            .kalima = FrameKalima()};
    Effects::ModelEffectDrawResources effectResources{*MapTerrain().heights, clock};
    effectResources.onPose = [&](const Actors::Drawing::DrawnObject& object)
    { return Actors::Drawing::PublishPose(FramePoseCarry(), m_worldModels, object, true); };
    effectResources.onUntranslatedPose = [&](const Actors::Drawing::DrawnObject& object)
    { return Actors::Drawing::PublishPose(FramePoseCarry(), m_worldModels, object, false); };
    effectResources.posedMeshes = [&]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry().meshes); };
    effectResources.sprites = &FrameSpritesForDraw();
    effectResources.dynamicLighting = &FrameLighting();
    effectResources.attributes = &attributes;
    effectResources.siegeActive = runtime.castleFlags.siegeActive;
    effectResources.random = &FrameCloth().random;
    effectResources.itemContext = &itemContext;
    effectResources.kalimaPass = &kalimaPass;
    effectResources.kalimaTail = &MapScripts::Kalima::DrawKalimaObjectTail;
    effectResources.heroByte1a1 = world.Hero().byte1a1;
    effectResources.originalFrame = frames > 0;
    effectResources.effects = &FrameEffects();
    effectResources.particles = &FrameParticles();
    effectResources.effectSpawner = &m_effectSpawner;
    effectResources.posedBones = [&]() { return std::span<const Math::BoneTransform>(FramePoseCarry().bones); };
    const auto effects = FrameEffects().Effects();
    const GameTailPassCallbacks callbacks{
        [&](GameTailStage stage, std::uint8_t mode) -> Core::Expected<void, std::string>
        {
            switch (stage)
            {
            case GameTailStage::WorldLeaves:
            case GameTailStage::EyeLeaves:
                // 0x5307b2: the 34's 0x66 is drawn only with the Crywolf weather at 1.
                return DrawGameLeaves(canvas.models, world.Leaves(), runtime.map, view, runtime.weather.crywolf);
            case GameTailStage::Joints:
                return Joints::DrawJoints(canvas.models, tail.joints, mode, jointResources);
            case GameTailStage::ModelEffects:
                return Effects::DrawGameModelEffects(canvas.models, m_worldModels, effects, m_frustum, &FrameLighting(),
                                                     canvas.frameClock, 0, effectResources, mode);
            case GameTailStage::Ribbons:
                return Effects::DrawRibbons(canvas.models, tail.ribbons);
            case GameTailStage::MarkSpritesSeen:
                // Replay keeps the sample from before the first eye. The second 0x549510 does not overwrite it: mode 1
                // keeps sprites and mode 2 consumes that same table plus the ones emitted between passes.
                if (mode != 2)
                {
                    if (frames > 0)
                    {
                        m_spriteReplay = FrameSpritesForDraw();
                        m_spriteReplayValid = true;
                    }
                    else if (m_spriteReplayValid)
                    {
                        FrameSpritesForDraw() = m_spriteReplay;
                    }
                }
                FrameSpritesForDraw().MarkSeen();
                return {};
            case GameTailStage::BeginEye:
            case GameTailStage::BeginWorld:
                BeginGameTailPass(canvas.models, pass, stage == GameTailStage::BeginEye, canvas.flushModels);
                return {};
            case GameTailStage::Sprites:
                Particles::DrawFrameSprites(canvas.models, FrameSpritesForDraw(), m_worldModels, view, mode);
                return {};
            case GameTailStage::Particles:
                return Effects::DrawGameParticles(canvas.models, FrameParticles(), m_worldModels, view, clock, mode);
            case GameTailStage::Damage:
                return Combat::DrawDamage(canvas.models, tail.damage, mode, view);
            case GameTailStage::KalimaWater:
                return DrawKalimaWater(canvas);
            }
            return Core::Unexpected(std::string("0x63750d: etapa de cola desconocida"));
        },
        [&]() -> Core::Expected<bool, std::string> { return FrameKalima() != nullptr; }};
    return RunGameTailPasses(runtime.map, runtime.heroCellLayer, callbacks);
}
Core::Expected<void, std::string> GameScene::DrawKalimaWater(Render::Frame::SceneCanvas& canvas)
{
    auto* kalima = FrameKalima();
    if (kalima == nullptr)
        return {}; // 0x4378a0, no owner: the wrapper does not enter 0x41cca0/0x41cf00.
    const float time = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
    Kernel::KalimaFrameContext context{FrameCloth().logicSteps, time, 0, 0, FrameCloth().random};
    context.readHeroX = [&]() -> Core::Expected<std::int32_t, std::string> { return ReadFrameHeroCell(true); };
    context.readHeroY = [&]() -> Core::Expected<std::int32_t, std::string> { return ReadFrameHeroCell(false); };
    if (auto updated = kalima->Update(context); !updated.HasValue())
        return updated;
    // 0x41cf00 caller: arguments pushed Y and then X, each in its own logical access.
    const auto y = ReadFrameHeroCell(false);
    const auto x = ReadFrameHeroCell(true);
    return kalima->Draw(canvas.models, x, y);
}
} // namespace Client::Scenes
