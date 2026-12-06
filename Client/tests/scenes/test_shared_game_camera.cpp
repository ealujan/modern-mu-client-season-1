#include "Kernel/PacingControl.h"
#include "Kernel/PacingMode.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Input/InputState.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Models/Animation.h"
#include "Models/Cloth.h"
#include "Render/Pass3D.h"
#include "Scenes/CharacterSelectScene.h"
#include "FrontEnd/CharacterSlots.h"
#include "Tables/GameData.h"
#include "Scenes/GameScene.h"
#include "Scenes/IScene.h"
#include "FrontEnd/LoginModels.h"
#include "Scenes/LoginScene.h"
#include "Camera/SceneCameras.h"
#include "Scenes/SceneContext.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/WorldState.h"
#include "Assets/TextureSets.h"
#include "Camera/GameCamera.h"
#include "Weather/Leaves.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"
#include "Session/ModuleStates.h"

#include "Session/RuntimeStates.h"
#include "Maps/MapId.h"
#include "support/FakeTextureStore.h"
#include "support/FixedRandom.h"
#include "support/GoldenDir.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "support/SessionHarness.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono> // IWYU pragma: keep — include-cleaner does not see the chrono_literals literals.
#include <initializer_list>
#include <memory>
#include <utility>

namespace
{
using Client::Camera::GameCamera;
using Client::Camera::GameCameraInput;
using Client::Camera::StepGameCamera;
using namespace std::chrono_literals;

class SharedGameCameraTest : public testing::Test
{
protected:
    void SetUp() override
    {
        Client::Tests::WriteTextureSet(m_folder.Path(), Client::Assets::LoginTextureSet);
        Client::Tests::WriteTextureSet(m_folder.Path(), Client::Assets::SelectionTextureSet);
        Client::Tests::WriteTextureSet(m_folder.Path(), Client::Assets::WindowTextureSet);
    }

    Client::Scenes::SceneContext Context(Client::Kernel::PacingMode pacing = Client::Kernel::PacingMode::Smooth)
    {
        return {.dataRoot = m_folder.Path(),
                .textures = m_store,
                .log = m_log,
                .pacing = pacing == Client::Kernel::PacingMode::Original ? &m_originalPace : nullptr,
                .camera = &m_camera,
                .cameraInput = &m_cameraInput,
                .states = &m_states};
    }

    Client::Render::Pass3D Frame(Client::Scenes::IScene& scene, Client::Core::Duration clock)
    {
        auto& canvas = m_target.BeginFrame(clock);
        scene.Render(canvas, 0.0f);
        m_target.Present();
        const auto& events = m_target.frames.back().events;
        const auto models =
            std::ranges::find(events, Client::Tests::FrameEvent::Kind::Models, &Client::Tests::FrameEvent::kind);
        EXPECT_NE(models, events.end());
        if (models == events.end() || !models->pass)
            return {};
        return *models->pass;
    }

    Client::Scenes::SceneContext SelectionContext(Client::FrontEnd::SelectionState& state)
    {
        auto terrain = Client::Terrain::LoadWorldTerrain(Client::Tests::RepoDataDir(), 55);
        EXPECT_TRUE(terrain.HasValue());
        if (terrain.HasValue())
        {
            state.RetainTerrain(Client::Maps::MapId{55}, std::move(terrain).Value());
        }
        auto context = Context();
        context.dataRoot = Client::Tests::RepoDataDir();
        context.selection = &state;
        return context;
    }

    Client::Tests::TemporaryFolder m_folder{"shared-camera"};
    Client::Tests::FakeTextureStore m_store;
    Client::Tests::RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, Client::Core::LogLevel::Debug};
    Client::Tests::RecordingFrameTarget m_target;
    Client::Session::ModuleStates m_states;
    Client::FrontEnd::SingleModelLibrary m_models;
    Client::Tables::GameData m_data;
    GameCamera m_camera;
    Client::Kernel::PacingControl m_originalPace{.mode = Client::Kernel::PacingMode::Original};
    GameCameraInput m_cameraInput;
};

TEST_F(SharedGameCameraTest, LoginAndSelectionDrawWithTheZoomLeftByTheGame)
{
    m_camera.zoom = 210.0f;
    Client::Scenes::LoginScene login(Context(), m_data, m_models, nullptr, "1.0", Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    EXPECT_EQ(m_camera.zoom, 210.0f);
    auto expected = Client::Camera::LoginCamera();
    expected.position = {12636.5791015625f, 12819.4208984375f, 579.0f};
    EXPECT_EQ(Frame(login, 0ns).view,
              Client::Render::MakePass3D({640, 480}, Client::Camera::WorldViewport, expected).view);
    EXPECT_EQ(m_camera.zoom, 200.0f);
    login.Leave();

    Client::Scenes::CharacterSelectScene selection(Context(), m_data, m_models, nullptr);
    ASSERT_TRUE(selection.Enter().HasValue());
    EXPECT_EQ(m_camera.zoom, 200.0f);
    auto selected = Client::Camera::SelectionCamera();
    selected.position = {13774.6494140625f, 14616.3505859375f, 543.0f};
    const auto selectedPass = Client::Render::MakePass3D({640, 480}, Client::Camera::WorldViewport, selected);
    const auto drawn = Frame(selection, 0ns);
    EXPECT_EQ(drawn.view, selectedPass.view);
    EXPECT_EQ(drawn.projection, selectedPass.projection);
    EXPECT_EQ(drawn.farPlane, selectedPass.farPlane);
    EXPECT_EQ(m_camera.zoom, 190.0f);
    EXPECT_EQ(m_camera.yaw, -45.0f);
    selection.Leave();
}

TEST_F(SharedGameCameraTest, IntermediateDrawsAndLogicStepsDoNotConsumeCameraFrames)
{
    m_camera.zoom = 210.0f;
    Client::Scenes::LoginScene login(Context(), m_data, m_models, nullptr, "1.0", Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    const auto first = Frame(login, 0ns);
    for (int k = 0; k < 3; ++k)
        login.Step(Client::Input::InputState{});
    EXPECT_EQ(m_camera.zoom, 200.0f);
    EXPECT_EQ(Frame(login, 1ms).view, first.view);
    EXPECT_EQ(Frame(login, 40ms).view, first.view);
    EXPECT_EQ(m_camera.zoom, 200.0f);
    static_cast<void>(Frame(login, Client::Models::OriginalFrameTime));
    EXPECT_EQ(m_camera.zoom, 190.0f);
    login.Leave();
    Client::Scenes::CharacterSelectScene selection(Context(), m_data, m_models, nullptr);
    ASSERT_TRUE(selection.Enter().HasValue());
    const auto selected = Frame(selection, 0ns);
    EXPECT_EQ(m_camera.zoom, 180.0f);
    EXPECT_EQ(Frame(selection, 1ms).view, selected.view);
    EXPECT_EQ(m_camera.zoom, 180.0f);
    selection.Leave();
}

// ADR0005: each entry's first draw counts one frame; the carry of another entry is not recovered.
TEST_F(SharedGameCameraTest, DecoupledReentryStartsOneFrameAndPreservesTheCameraState)
{
    m_camera.zoom = 210.0f;
    m_camera.fixedHeight = 1201.0f;
    Client::Scenes::LoginScene login(Context(), m_data, m_models, nullptr, "1.0", Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    const auto first = Frame(login, 0ns);
    EXPECT_EQ(Frame(login, 40ms).view, first.view);
    EXPECT_EQ(m_camera.zoom, 200.0f);
    login.Leave();
    ASSERT_TRUE(login.Enter().HasValue());
    EXPECT_EQ(m_camera.zoom, 200.0f);
    EXPECT_EQ(m_camera.fixedHeight, 1201.0f);
    const auto next = Frame(login, 40ms);
    EXPECT_EQ(m_camera.zoom, 190.0f);
    EXPECT_EQ(Frame(login, 41ms).view, next.view);
    EXPECT_EQ(m_camera.zoom, 190.0f);
    login.Leave();
}

TEST_F(SharedGameCameraTest, FaithfulDrawsAdvanceEvenAtTheSameClockAndReentryKeepsTheState)
{
    m_camera.zoom = 210.0f;
    m_camera.fixedHeight = 1201.0f;
    Client::Scenes::LoginScene login(Context(Client::Kernel::PacingMode::Original), m_data, m_models, nullptr, "1.0",
                                     Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    static_cast<void>(Frame(login, 0ns));
    static_cast<void>(Frame(login, 0ns));
    EXPECT_EQ(m_camera.zoom, 190.0f);
    login.Leave();
    ASSERT_TRUE(login.Enter().HasValue());
    EXPECT_EQ(m_camera.zoom, 190.0f);
    static_cast<void>(Frame(login, 0ns));
    EXPECT_EQ(m_camera.zoom, 180.0f);
    EXPECT_EQ(m_camera.fixedHeight, 1201.0f);
    login.Leave();
    Client::Scenes::CharacterSelectScene selection(Context(Client::Kernel::PacingMode::Original), m_data, m_models,
                                                   nullptr);
    ASSERT_TRUE(selection.Enter().HasValue());
    static_cast<void>(Frame(selection, 0ns));
    static_cast<void>(Frame(selection, 0ns));
    EXPECT_EQ(m_camera.zoom, 160.0f);
    EXPECT_EQ(m_camera.fixedHeight, 1201.0f);
    selection.Leave();
}

TEST_F(SharedGameCameraTest, TheGameOnlyWritesTheYawInItsFirstLogicStep)
{
    m_camera.yaw = -40.0f;
    m_camera.distance = 3200.0f;
    m_camera.zoom = 210.0f;
    m_camera.fixedHeight = 1201.0f;
    // The game does not enter without the wait (the WorldState) and the rand() its closures spend.
    Client::Models::ClothWorld cloth;
    Client::Kernel::WorldState world;
    auto context = Context();
    context.cloth = &cloth;
    context.world = &world;
    Client::Scenes::GameScene game(context, nullptr);
    ASSERT_TRUE(game.Enter().HasValue());
    game.Step(Client::Input::InputState{});
    EXPECT_EQ(m_camera.yaw, -45.0f);
    EXPECT_EQ(m_camera.distance, 3200.0f);
    EXPECT_EQ(m_camera.zoom, 210.0f);
    EXPECT_EQ(m_camera.fixedHeight, 1201.0f);
    m_camera.yaw = -36.0f;
    game.Step(Client::Input::InputState{});
    EXPECT_EQ(m_camera.yaw, -36.0f);
}

TEST_F(SharedGameCameraTest, SelectionWaitsForTheListThenDrawsEvenWhenTheReceivedListIsEmpty)
{
    Client::Tests::LoggedInSession online;
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    m_camera.zoom = 210.0f;
    m_camera.distance = 3200.0f;
    m_cameraInput.hero = {17500.0f, 20000.0f, 165.0f};
    Client::Scenes::CharacterSelectScene selection(Context(), m_data, m_models, &online.session);
    ASSERT_TRUE(selection.Enter().HasValue());
    // The session is waiting for F3/00: no carry or camera is consumed yet.
    for (auto clock : {0ns, std::chrono::duration_cast<Client::Core::Duration>(1s)})
    {
        selection.Render(m_target.BeginFrame(clock), 0.0f);
        m_target.Present();
        EXPECT_EQ(m_camera.zoom, 210.0f);
        EXPECT_EQ(m_camera.distance, 3200.0f);
        EXPECT_FALSE(m_camera.lastFrameDistance.has_value());
        EXPECT_EQ(m_cameraInput.hero, (glm::vec3{17500.0f, 20000.0f, 165.0f}));
    }
    online.ReceiveTheList({});
    selection.Step(Client::Input::InputState{});
    EXPECT_EQ(m_cameraInput.hero.z, 165.0f);
    // The first draw comes later than the last wait, without recovering that time.
    EXPECT_EQ(Frame(selection, 2s).farPlane, 3000.0f);
    EXPECT_EQ(m_camera.zoom, 200.0f);
    EXPECT_NE(m_camera.distance, 3200.0f);
    EXPECT_EQ(m_cameraInput.hero, (glm::vec3{17500.0f, 20000.0f, Client::FrontEnd::CharacterSlotHeight}));
    selection.Leave();
}

TEST_F(SharedGameCameraTest, ReceivingSlotZeroWritesTheSharedHeroXYBeforeTheCameraDraw)
{
    Client::Tests::LoggedInSession online;
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    m_cameraInput.hero = {17500.0f, 20000.0f, 165.0f};
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState state(world, world.States().guild);
    Client::Scenes::CharacterSelectScene selection(SelectionContext(state), m_data, m_models, &online.session);
    ASSERT_TRUE(selection.Enter().HasValue());
    online.ReceiveTheList({{0, "char0001"}});
    ASSERT_TRUE(state.ApplyCharacterList(*online.session.Characters(), m_camera, m_cameraInput).HasValue());
    selection.Step(Client::Input::InputState{});
    // 0x5172c4/0x5172ca: 0x517270's writes to slot0, which Hero points to.
    EXPECT_EQ(m_cameraInput.hero.x, Client::FrontEnd::CharacterSlots[0].position.x);
    EXPECT_EQ(m_cameraInput.hero.y, Client::FrontEnd::CharacterSlots[0].position.y);
    EXPECT_EQ(Frame(selection, 0ns).farPlane, Client::Camera::SelectionCamera().farPlane);
    selection.Leave();
}

TEST_F(SharedGameCameraTest, TheSlotZeroSelectionPassDoesNotDependOnInitialHeroZ)
{
    const auto expected =
        Client::Render::MakePass3D({640, 480}, Client::Camera::WorldViewport, Client::Camera::SelectionCamera());
    // Synthetic Z values to isolate the camera computation; none is the actor's original Z.
    for (float initialZ : {-10000.0f, 1000000.0f})
    {
        m_camera = {};
        m_cameraInput.hero = {17500.0f, 20000.0f, initialZ};
        Client::Tests::LoggedInSession online;
        ASSERT_NO_FATAL_FAILURE(online.LogIn());
        Client::Kernel::WorldState world;
        Client::FrontEnd::SelectionState state(world, world.States().guild);
        Client::Scenes::CharacterSelectScene selection(SelectionContext(state), m_data, m_models, &online.session);
        ASSERT_TRUE(selection.Enter().HasValue());
        online.ReceiveTheList({{0, "char0001"}});
        ASSERT_TRUE(state.ApplyCharacterList(*online.session.Characters(), m_camera, m_cameraInput).HasValue());
        selection.Step(Client::Input::InputState{});
        // Z is isolated after the real build, which already wrote the selection's XY.
        m_cameraInput.hero.z = initialZ;
        const auto drawn = Frame(selection, 0ns);
        EXPECT_EQ(drawn.view, expected.view);
        EXPECT_EQ(drawn.projection, expected.projection);
        EXPECT_EQ(drawn.farPlane, expected.farPlane);
        selection.Leave();
    }
}

TEST_F(SharedGameCameraTest, ReenteringWithTheSameSlotZeroRefreshesTheSharedHeroXY)
{
    Client::Tests::LoggedInSession online;
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    Client::Kernel::WorldState world;
    Client::FrontEnd::SelectionState state(world, world.States().guild);
    const auto context = SelectionContext(state);
    Client::Scenes::CharacterSelectScene selection(context, m_data, m_models, &online.session);
    ASSERT_TRUE(selection.Enter().HasValue());
    online.ReceiveTheList({{0, "char0001"}});
    ASSERT_TRUE(state.ApplyCharacterList(*online.session.Characters(), m_camera, m_cameraInput).HasValue());
    selection.Step(Client::Input::InputState{});
    static_cast<void>(Frame(selection, 0ns));
    selection.Leave();

    Client::Scenes::LoginScene login(context, m_data, m_models, nullptr, "1.0", Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    static_cast<void>(Frame(login, 0ns));
    EXPECT_EQ(m_cameraInput.hero, Client::Camera::LoginHeroPosition);
    login.Leave();

    // The same list arrives again: the visual equality does not skip this real build.
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    ASSERT_TRUE(selection.Enter().HasValue());
    EXPECT_TRUE(selection.HoldsTheLastFrame());
    online.ReceiveTheList({{0, "char0001"}});
    ASSERT_TRUE(state.ApplyCharacterList(*online.session.Characters(), m_camera, m_cameraInput).HasValue());
    EXPECT_TRUE(selection.HoldsTheLastFrame());
    selection.Step(Client::Input::InputState{});
    EXPECT_FALSE(selection.HoldsTheLastFrame());
    EXPECT_EQ(m_cameraInput.hero.x, Client::FrontEnd::CharacterSlots[0].position.x);
    EXPECT_EQ(m_cameraInput.hero.y, Client::FrontEnd::CharacterSlots[0].position.y);
    selection.Leave();
}

TEST_F(SharedGameCameraTest, LoginPreservesTheHeroUntilItsFirstDrawAndOnlyResetsYawOnEntry)
{
    m_cameraInput.hero = {17500.0f, 20000.0f, 165.0f};
    m_camera.yaw = -40.0f;
    m_camera.distance = 3200.0f;
    m_camera.zoom = 210.0f;
    m_camera.fixedHeight = 1201.0f;
    Client::Scenes::LoginScene login(Context(), m_data, m_models, nullptr, "1.0", Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    EXPECT_EQ(m_cameraInput.hero, (glm::vec3{17500.0f, 20000.0f, 165.0f}));
    EXPECT_EQ(m_camera.yaw, 0.0f);
    EXPECT_EQ(m_camera.distance, 3200.0f);
    EXPECT_EQ(m_camera.zoom, 210.0f);
    EXPECT_EQ(m_camera.fixedHeight, 1201.0f);
    EXPECT_EQ(Frame(login, 0ns).farPlane, 20400.0f);
    EXPECT_EQ(m_cameraInput.hero, Client::Camera::LoginHeroPosition);
    login.Leave();
}

TEST_F(SharedGameCameraTest, TheFixedHeightIsSharedWithHeightQueriesAndTerrainVertices)
{
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    auto mapping = std::make_unique<Client::Data::Terrain::TerrainMapping>();
    auto lighting = std::make_unique<Client::Terrain::TerrainLighting>();
    attributes->cells.fill(0x40);
    mapping->layer1.fill(0);
    mapping->layer2.fill(0xff);
    Client::Terrain::TerrainView view;
    view.heights = heights.get();
    view.attributes = attributes.get();
    view.mapping = mapping.get();
    view.lighting = lighting.get();
    const auto check = [&](float expected)
    {
        EXPECT_EQ(Client::Terrain::TerrainHeightAt(*heights, *attributes, 100.0f, 100.0f, m_camera.fixedHeight),
                  expected);
        EXPECT_EQ(Client::Terrain::TerrainHeightAt(*heights, *attributes, 100.0f, 30000.0f, m_camera.fixedHeight),
                  expected);
        view.fixedHeight = m_camera.fixedHeight;
        Client::Render::ModelBatch batch;
        batch.Begin({});
        Client::Terrain::DrawTerrainCell(batch, view, {}, 10, 10);
        ASSERT_FALSE(batch.Vertices().empty());
        for (const auto& vertex : batch.Vertices())
            EXPECT_EQ(vertex.position.z, expected);
    };
    check(1200.0f);
    GameCameraInput input;
    input.cellAttribute = 0x40;
    static_cast<void>(StepGameCamera(m_camera, input));
    check(1201.0f);
    input.cellAttribute = 0;
    input.scene = Client::Terrain::CullingScene::Login;
    input.map = 55;
    static_cast<void>(StepGameCamera(m_camera, input));
    input.scene = Client::Terrain::CullingScene::CharacterSelect;
    input.map = 54;
    static_cast<void>(StepGameCamera(m_camera, input));
    check(1201.0f);
}
// A large D makes the cap of 64 observable; with a normal D it would have converged earlier.
TEST_F(SharedGameCameraTest, ALongDrawUsesTheExistingOriginalFrameLimit)
{
    m_camera.distance = 0x1p100f;
    GameCamera expected = m_camera;
    GameCameraInput input;
    input.scene = Client::Terrain::CullingScene::Login;
    input.map = 55;
    input.hero = Client::Camera::LoginHeroPosition;
    for (int frame = 0; frame < 1 + Client::Models::MaxOriginalFramesPerDraw; ++frame)
        static_cast<void>(StepGameCamera(expected, input));
    Client::Scenes::LoginScene login(Context(), m_data, m_models, nullptr, "1.0", Client::Tests::FixedSeed);
    ASSERT_TRUE(login.Enter().HasValue());
    static_cast<void>(Frame(login, 0ns));
    static_cast<void>(Frame(login, 100s));
    EXPECT_EQ(m_camera.distance, expected.distance);
    login.Leave();
}

TEST_F(SharedGameCameraTest, TheEmbersUseTheCurrentSharedGroundHeight)
{
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    attributes->cells.fill(0x40);
    Client::Weather::Leaves leaves;
    for (auto& leaf : leaves.All())
    {
        leaf.alive = true;
        leaf.position = {100.0f, 100.0f, 1200.5f};
        leaf.light = {1.0f, 1.0f, 1.0f};
    }
    Client::Weather::EmberWorld world;
    world.heights = heights.get();
    world.attributes = attributes.get();
    world.fixedHeight = 1201.0f;
    Client::Crt::CrtRandom random{1};
    Client::Weather::StepLoginEmbers(leaves, world, random);
    EXPECT_EQ(leaves.All()[0].position.z, 1201.0f);
    EXPECT_EQ(leaves.All()[0].light.x, 0.95f);
}

} // namespace
