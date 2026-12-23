#include "Movement/GameMovementState.h"
#include "Maps/MapId.h"
#include "Scenes/GameScene.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Input/InputState.h"
#include "Scenes/SceneManager.h"
#include "Scenes/IScene.h"
#include "Scenes/WorldLoadingScene.h"
#include "MapScripts/Noria/NoriaObjectStep.h"
#include "Kernel/WorldObject.h"
#include "Assets/GameModels.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Session/MapLoad.h"
#include "Kernel/WorldState.h"
#include "Session/RuntimeStates.h"
#include "Terrain/DynamicWorldLight.h"
#include "Core/Log.h"
#include "Tables/SkillTable.h"
#include "Core/ILogSink.h"
#include "Kernel/SceneId.h"
#include "Scenes/SceneContext.h"
#include "Models/Cloth.h"
#include "Render/TextureSlot.h"
#include "Terrain/TerrainLighting.h"
#include "Effects/ModelEffects.h"
#include "Kernel/KalimaWater.h"
#include "Session/ModuleStates.h"
#include "WorldObjects/WorldObjectsState.h"
#include "support/FakeClock.h"
#include "support/FakeSceneFrameHooks.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/WindowPanels.h"
#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <optional>
#include <ratio>

namespace
{
struct FrameFixture
{
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeTextureStore textures;
    Client::Tests::FakeClock clock;
    Client::Models::ClothWorld cloth;
    Client::Kernel::WorldState world;
    Client::Tests::WindowPanels windowPanels{world, cloth.random};
    Client::Session::ModuleStates states;
    Client::Assets::GameModels models;
    // The hero's step reads its skill from Skill.bmd (0x5526f0); these tests do not look at skills.
    Client::Tables::SkillTable skills{std::vector<std::byte>(Client::Tables::SkillTableSize)};
    Client::Tests::RecordingFrameTarget target;
    Client::Tests::FakeSceneFrameHooks hooks;
    std::unique_ptr<Client::Scenes::GameScene> scene;
};
class GameSceneTailIntegrationTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        m_frame = std::make_unique<FrameFixture>();
        auto& frame = *m_frame;
        const auto models = frame.models.Load(m_dataRoot, frame.textures, frame.log);
        ASSERT_TRUE(models.HasValue()) << models.Error();
        frame.world.CurrentMap() = Client::Maps::MapId{0};
        const auto loaded = Client::Session::LoadMap(
            0, {m_dataRoot, frame.world, frame.states.terrain, Client::Kernel::SceneId::Game, 0, frame.cloth.random});
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        frame.world.DrawingEnabled() = true;
        frame.world.Actors()[0].position = {13550, 12550, 0};
        // As the world entry (WorldEntry) leaves it: with the equipment at 0, the HUD's durability warnings (0x5aac20)
        // would read Item.bmd, which this draw does not load.
        frame.world.OwnCharacter().ClearEquipmentForEntry();
        frame.scene = std::make_unique<Client::Scenes::GameScene>(
            Client::Scenes::SceneContext{.dataRoot = m_dataRoot,
                                         .textures = frame.textures,
                                         .log = frame.log,
                                         .clock = &frame.clock,
                                         .cloth = &frame.cloth,
                                         .world = &frame.world,
                                         .states = &frame.states},
            nullptr, &frame.models, nullptr, &frame.models.TextureSlots(), nullptr, &frame.skills);
        ASSERT_TRUE(frame.scene->Enter().HasValue());
    }
    // GameClient::BeforeSceneFrame: the orchestrator's publisher (0x639482), once per frame.
    void PublishFrame(Client::Core::Duration now)
    {
        const float clock = static_cast<float>(std::chrono::duration<double, std::milli>(now).count());
        Client::Actors::Drawing::UpdateGameItemGlowPulse(m_frame->world.States().itemRender, clock);
    }
    void Render()
    {
        PublishFrame(m_frame->clock.Now());
        m_frame->scene->PrepareFrame();
        auto& canvas = m_frame->target.BeginFrame(m_frame->clock.Now());
        m_frame->scene->Render(canvas);
        m_frame->target.Present();
    }
    Client::Scenes::SceneContext Context()
    {
        auto& frame = *m_frame;
        return {.dataRoot = m_dataRoot,
                .textures = frame.textures,
                .log = frame.log,
                .clock = &frame.clock,
                .cloth = &frame.cloth,
                .world = &frame.world,
                .states = &frame.states};
    }
    std::unique_ptr<Client::Scenes::SceneManager> MakeManager(Client::Kernel::SceneId first)
    {
        auto& frame = *m_frame;
        frame.hooks.beforeSceneFrame = [this](Client::Core::Duration now) { PublishFrame(now); };
        auto manager = std::make_unique<Client::Scenes::SceneManager>(
            [&](Client::Kernel::SceneId id) -> std::unique_ptr<Client::Scenes::IScene>
            {
                if (id == Client::Kernel::SceneId::Game)
                    return std::move(frame.scene);
                if (id == Client::Kernel::SceneId::WorldLoading)
                    return std::make_unique<Client::Scenes::WorldLoadingScene>(Context());
                return nullptr;
            },
            frame.target, frame.clock, frame.hooks, frame.log);
        EXPECT_TRUE(manager->Start(first).HasValue());
        return manager;
    }
    // A frame of the original with two 40 ms steps: the steps, then the draw.
    void NextOriginalRender()
    {
        auto& frame = *m_frame;
        frame.clock.Advance(std::chrono::milliseconds{80});
        const Client::Input::InputState input;
        frame.scene->Step(input);
        frame.scene->Step(input);
        ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
        Render();
    }
    std::unique_ptr<FrameFixture> m_frame;
};
} // namespace

TEST_F(GameSceneTailIntegrationTest, LiveMovingLightReceivesTheRealSpriteAndLightOwners)
{
    auto& frame = *m_frame;
    auto& effect = frame.world.Map().effects.Effects().back();
    effect.alive = true;
    effect.type = 0x5e8;
    effect.transform.scale = 1;
    effect.transform.position = frame.world.Actors()[0].position;
    effect.light = {0.1f, 0.2f, 0.3f};
    const auto before =
        std::make_unique<Client::Terrain::TerrainLighting>(frame.states.terrain.dynamicLight.Lighting());
    Render();
    ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
    EXPECT_NE(frame.states.terrain.dynamicLight.Lighting().cells, before->cells);
    EXPECT_TRUE(frame.target.frames.back().presented);
}

TEST_F(GameSceneTailIntegrationTest, TheFramePulsePrecedesEvenAFailingWorldDraw)
{
    auto& frame = *m_frame;
    auto& items = frame.world.States().itemRender;
    EXPECT_EQ(items.glowPulse, 0);
    // Without the mapping, 0x6371a0 stops (the map is not loaded) after the publisher 0x639482.
    frame.states.terrain.current.mapping.reset();
    Render();
    ASSERT_TRUE(frame.scene->Failure().has_value());
    EXPECT_NE(frame.scene->Failure()->find("no está cargado"), std::string::npos) << *frame.scene->Failure();
    EXPECT_FLOAT_EQ(items.glowPulse, 0.6f);
    EXPECT_EQ(items.specialPulse.x, 0.5f);
    EXPECT_EQ(items.specialPulse.y, 0.01f);
}

TEST_F(GameSceneTailIntegrationTest, KalimaWaterRunsWithAnExplicitEmptyObjectTable)
{
    auto& frame = *m_frame;
    frame.world.CurrentMap() = Client::Maps::MapId{24};
    const auto loaded = Client::Session::LoadMap(
        24, {m_dataRoot, frame.world, frame.states.terrain, Client::Kernel::SceneId::Game, 0, frame.cloth.random});
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    ASSERT_NE(frame.world.Map().kalima, nullptr);
    // Isolates the water tail; it does not credit the per-type bodies of this map's objects.
    frame.world.Map().objects.clear();
    frame.world.Actors()[0].position = {12850, 12850, 400};
    frame.world.Actors()[0].cellX = 128;
    frame.world.Actors()[0].cellY = 128;
    frame.cloth.logicSteps = 1;
    Render();
    ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
    EXPECT_TRUE(frame.target.frames.back().presented);
    EXPECT_NE(frame.cloth.random.State(), 0u);
}

TEST_F(GameSceneTailIntegrationTest, ReloadingTheSameMapInvalidatesTheGroundReplayBeforeAnIntermediateDraw)
{
    auto& frame = *m_frame;
    auto arrival = [&](float offset)
    {
        auto position = frame.world.Actors()[0].position;
        position.x += offset;
        const auto index = frame.world.Map().effects.Create(0x61f, position, {}, {1, 1, 1}, 1);
        EXPECT_TRUE(index.has_value());
        if (index)
            frame.world.Map().effects.Effects()[*index].seen = true;
    };
    auto firstRingX = [](const Client::Tests::RecordedFrame& recorded) -> std::optional<float>
    {
        for (const auto& event : recorded.events)
            for (const auto& command : event.modelCommands)
                if (command.vertexCount > 0 && command.state.texture == Client::Render::TextureSlot{0x61f})
                    return event.modelVertices[command.firstVertex].position.x;
        return std::nullopt;
    };
    arrival(0);
    Render();
    ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
    const auto previousX = firstRingX(frame.target.frames.back());
    ASSERT_TRUE(previousX.has_value());
    const auto loaded = Client::Session::LoadMap(
        0, {m_dataRoot, frame.world, frame.states.terrain, Client::Kernel::SceneId::Game, 0, frame.cloth.random});
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    arrival(100);
    Render();
    ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
    const auto currentX = firstRingX(frame.target.frames.back());
    ASSERT_TRUE(currentX.has_value());
    EXPECT_FLOAT_EQ(*currentX - *previousX, 100);
}

TEST_F(GameSceneTailIntegrationTest, ReloadInvalidatesDurableNoriaMaterialsBeforeTheNextModelLoad)
{
    auto& frame = *m_frame;
    Render();
    ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
    for (const std::uint8_t map : std::array<std::uint8_t, 2>{0, 2})
    {
        ASSERT_TRUE(Client::Session::LoadMap(3, {m_dataRoot, frame.world, frame.states.terrain,
                                                 Client::Kernel::SceneId::Game, 0, frame.cloth.random})
                        .HasValue());
        auto& state = frame.world.States().worldObjects.modelState;
        for (const std::int16_t type : std::array<std::int16_t, 2>{0x2a, 0x2b})
        {
            Client::Kernel::WorldObject object;
            object.type = type;
            ASSERT_TRUE(Client::MapScripts::Noria::StepNoriaObject(object, frame.cloth.random, {.modelState = &state})
                            .HasValue());
            ASSERT_EQ(state.unlitMeshes.at(type), 0);
        }
        ASSERT_TRUE(Client::Session::LoadMap(map, {m_dataRoot, frame.world, frame.states.terrain,
                                                   Client::Kernel::SceneId::Game, 0, frame.cloth.random})
                        .HasValue());
        NextOriginalRender();
        ASSERT_FALSE(frame.scene->Failure().has_value()) << *frame.scene->Failure();
        EXPECT_TRUE(state.unlitMeshes.empty())
            << "el cache hit del siguiente original no debe recuperar el material viejo";
    }
}

// A loop frame asks whether to draw (GameLoop): the question publishes the pulse, also when the frame is held.
TEST_F(GameSceneTailIntegrationTest, AHeldFramePublishesThePulseBeforeSkippingTheRender)
{
    auto& frame = *m_frame;
    Render();
    const auto frames = frame.target.frames.size();
    ASSERT_GT(frames, 0u);
    frame.world.States().movement.warpCounter = 31;
    auto manager = MakeManager(Client::Kernel::SceneId::Game);
    frame.clock.Advance(std::chrono::milliseconds{1000});
    manager->Poll();
    EXPECT_TRUE(manager->HoldsTheLastFrame());
    EXPECT_EQ(frame.target.frames.size(), frames);
    EXPECT_FALSE(manager->Failure());
    EXPECT_EQ(std::bit_cast<std::uint32_t>(frame.world.States().itemRender.glowPulse), 0x3ef913dcu);
}

TEST_F(GameSceneTailIntegrationTest, ADisabledWorldPublishesWithoutReadingTheWarpCounterOrRendering)
{
    auto& frame = *m_frame;
    Render();
    const auto frames = frame.target.frames.size();
    frame.world.DrawingEnabled() = false;
    frame.world.States().movement.warpCounter = 123;
    auto manager = MakeManager(Client::Kernel::SceneId::Game);
    frame.clock.Advance(std::chrono::milliseconds{1000});
    const auto random = frame.cloth.random.State();
    manager->Poll();
    EXPECT_TRUE(manager->HoldsTheLastFrame());
    EXPECT_EQ(frame.target.frames.size(), frames);
    EXPECT_EQ(frame.cloth.random.State(), random);
    EXPECT_EQ(frame.world.States().movement.warpCounter, 123);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(frame.world.States().itemRender.glowPulse), 0x3ef913dcu);
}

TEST_F(GameSceneTailIntegrationTest, TheOrchestratorPublishesDuringTheRealWorldLoadingSceneToo)
{
    auto& frame = *m_frame;
    auto manager = MakeManager(Client::Kernel::SceneId::WorldLoading);
    frame.clock.Advance(std::chrono::milliseconds{1000});
    manager->Poll();
    ASSERT_FALSE(manager->HoldsTheLastFrame());
    manager->Render();
    ASSERT_EQ(frame.target.frames.size(), 1u);
    EXPECT_TRUE(frame.target.frames[0].presented);
    // The mosaic is the world loading document's (test_loading_views); this scene has no host.
    EXPECT_TRUE(frame.target.frames[0].events.empty());
    EXPECT_EQ(std::bit_cast<std::uint32_t>(frame.world.States().itemRender.glowPulse), 0x3ef913dcu);
}

TEST_F(GameSceneTailIntegrationTest, AHeldFramePublishesThePulseOncePerFrame)
{
    auto& frame = *m_frame;
    frame.world.States().movement.warpCounter = 31;
    auto manager = MakeManager(Client::Kernel::SceneId::Game);
    ASSERT_TRUE(manager->HoldsTheLastFrame());
    EXPECT_FLOAT_EQ(frame.world.States().itemRender.glowPulse, 0.6f);
    frame.world.States().itemRender.glowPulse = 0.125f;
    static_cast<void>(manager->HoldsTheLastFrame()); // Asking again in the same frame does not publish twice.
    EXPECT_FLOAT_EQ(frame.world.States().itemRender.glowPulse, 0.125f);
    frame.clock.Advance(std::chrono::milliseconds{1});
    manager->Poll();
    ASSERT_TRUE(manager->HoldsTheLastFrame());
    EXPECT_NE(frame.world.States().itemRender.glowPulse, 0.125f);
    EXPECT_TRUE(frame.target.frames.empty());
}
