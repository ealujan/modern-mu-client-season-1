#include "Movement/GameMovementState.h"
#include "Scenes/GameScene.h"

#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Render/ModelVertex.h"
#include "Models/Cloth.h"
#include "Math/RoundedTransforms.h"
#include "Render/Pass3D.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Kernel/ActorState.h"
#include "Session/IWorldEntryPublisher.h"
#include "Tables/GameData.h"
#include "Tables/ModelSlot.h"
#include "Assets/GameModels.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Scenes/SceneManager.h"
#include "FrontEnd/SelectionState.h"
#include "Session/ModuleStates.h"
#include "Session/WorldEntry.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Camera/GameCamera.h"
#include "Kernel/ItemState.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainPickingSegment.h"

#include "support/SkinDocuments.h"
#include "support/FakeClock.h"
#include "support/FakeSceneFrameHooks.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/LetterMeasure.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/WindowPanels.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int4.hpp>
#include <glm/trigonometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// T15, bounded CPU coverage: real F3 03, Data terrain and 0/1/3 logical steps before the first draw. The real
// resources let it present the full frame and then a second one. RecordingFrameTarget watches BeginFrame/Present and
// the batches, with no GL or visual/VM comparison.
namespace
{
constexpr float SelectionFar = std::bit_cast<float>(std::uint32_t{0x4633ff9a});

// The game's 0x5fb570 around the entry cell's centre: F/T/N=2400/1128/456, half widths 1190 k and 540 k and 45° turn.
struct PolygonOffsets
{
    std::array<float, 4> x;
    std::array<float, 4> y;
};

// k = 1 for the culling width 640: the world width (0x5bb8d0) without windows, which 4:3 viewports keep.
constexpr PolygonOffsets WorldWidthPolygon{.x = {-17.40896797f, -0.57982755f, 8.57013416f, 0.93338096f},
                                           .y = {0.57982755f, 17.40896797f, -0.93338096f, -8.57013416f}};
// ADR 0031: 1920 x 1080 is anchored, and its Hud stops at 2× (decision 10): the picture is 984 rows from the screen's
// top, so the culling width is lround(432 · 1920 / 984) = 843.
constexpr PolygonOffsets WidenedPolygon{.x = {-20.07796560f, 2.08916908f, 9.78127552f, -0.27776038f},
                                        .y = {-2.08916908f, 20.07796560f, 0.27776038f, -9.78127552f}};

struct ViewportProbe
{
    Client::Core::PixelSize screen;
    glm::ivec4 viewport;
    float mouseX;
    float mouseY;
    float projectionX;
    glm::vec3 rayDelta;
    PolygonOffsets polygon;
    // ADR 0031: the world pass goes on under the picture to the screen's bottom.
    std::int32_t extendedBelow;
    std::string_view name;
};

// 0x620db0: height 432/480. The 768 leaves 691 picture pixels and 77 of strip below them, which every size has since
// ADR 0032 (48 at 640 × 480).
// 0x620480: analytic rays for pitch -48.5°, yaw -45°, fov 35° and far 2000; the ray takes the mouse's pixel, floored
// (ADR 0031). They do not use MakePass3D/RayThrough as the oracle.
constexpr std::array<ViewportProbe, 3> Viewports{{
    {{640, 480},
     {0, 48, 640, 432},
     481.75f,
     108.75f,
     2.14082649f,
     {-890.96847f, 1555.68950f, -1062.85695f},
     WorldWidthPolygon,
     48,
     "640x480"},
    {{1024, 768},
     {0, 77, 1024, 691},
     770.8f,
     174.0f,
     2.14020704f,
     {-889.21546f, 1555.16136f, -1064.68013f},
     WorldWidthPolygon,
     77,
     "1024x768"},
    {{1920, 1080},
     {0, 96, 1920, 984},
     1445.25f,
     244.6875f,
     1.62544234f,
     {-783.08973f, 1662.20117f, -1063.94956f},
     WidenedPolygon,
     96,
     "1920x1080"},
}};

// The viewport the world is drawn in: 0x620db0's picture, and on an anchored screen the rows under it.
glm::ivec4 DrawnViewportOf(const ViewportProbe& probe)
{
    return {probe.viewport.x, probe.viewport.y - probe.extendedBelow, probe.viewport.z,
            probe.viewport.w + probe.extendedBelow};
}

// gluPerspective's 1 / tan(17.5°), shrunk by the rows an extended pass adds under the picture.
float ProjectionYOf(const ViewportProbe& probe)
{
    constexpr float OriginalProjectionY = 3.17159480f;
    return OriginalProjectionY * static_cast<float>(probe.viewport.w) /
           static_cast<float>(probe.viewport.w + probe.extendedBelow);
}

struct EntryProbe
{
    std::uint8_t map;
    std::uint8_t x;
    std::uint8_t y;
    bool selectedSeen;
    std::string_view name;
};

constexpr std::array<EntryProbe, 2> Entries{{{0, 133, 127, true, "Lorencia"}, {2, 220, 30, false, "Devias"}}};
using ViewportCase = std::tuple<ViewportProbe, int, EntryProbe>;

// The selection's 0x5fb570: W640, F=13823.88, T=6497.223..., 45° turn and centre (12975, 15423, 333). Fixture of
// the last draw: the entry and the steps must not replace it.
constexpr Client::Terrain::TerrainPolygon SelectedPolygon{
    .x = {29.475204467773438f, 126.41022491455078f, 179.11355590820312f, 135.126220703125f},
    .y = {157.5697784423828f, 254.5048065185547f, 148.853759765625f, 104.866455078125f}};

class EntryPublisher final : public Client::Session::IWorldEntryPublisher
{
public:
    void PublishWorldEntry() override
    {
        ++calls;
    }

    int calls = 0;
};

class GameSceneViewportTest : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<ViewportCase>
{
protected:
    void EnterWorld()
    {
        const auto& [viewport, steps, entry] = GetParam();
        static_cast<void>(steps);
        m_target.SetScreen(viewport.screen);
        m_input.Apply({.kind = Client::Input::InputEvent::Kind::Motion, .x = viewport.mouseX, .y = viewport.mouseY});
        auto loadedData = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loadedData.HasValue()) << loadedData.Error();
        m_data = std::move(loadedData).Value();
        const auto loadedModels = m_models.Load(m_dataRoot, m_store, m_log);
        ASSERT_TRUE(loadedModels.HasValue()) << loadedModels.Error();
        m_world.OwnCharacter().ClearEquipmentForEntry();
        m_states.camera.trapezoid = SelectedPolygon;
        m_camera.farPlane = SelectionFar;
        m_camera.lastFrameDistance = 1000.0f;
        Client::Protocol::FrontEnd::CharacterSelectResult reply;
        reply.map = entry.map;
        reply.x = entry.x;
        reply.y = entry.y;
        reply.pk = 3;
        const Client::Kernel::WorldEntryResources resources{.world = m_world,
                                                            .selection = m_selection,
                                                            .dataRoot = m_dataRoot,
                                                            .cloth = m_cloth,
                                                            .camera = m_camera,
                                                            .cameraInput = m_cameraInput,
                                                            .models = m_models,
                                                            .items = &m_data.items->table,
                                                            .itemSetTables = &*m_data.itemSets,
                                                            .log = m_log,
                                                            .textMeasure = &m_letters,
                                                            .texts = &*m_data.text,
                                                            .states = &m_states};
        EntryPublisher publisher;
        const auto entered = Client::Session::ApplyWorldEntry(reply, 5, resources, publisher);
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        ASSERT_EQ(publisher.calls, 1);
        ASSERT_EQ(m_world.HeroIndex(), static_cast<std::size_t>(m_world.HeroSlot()));
        // The actor comes from 0x511290/0x512a30; the double only provides Player.bmd's 205 actions.
        ASSERT_EQ(Hero().type, Client::Tables::Word(Client::Tables::PlayerSkeletonModel));
        ASSERT_EQ(Hero().word376, 0xffff);
        ASSERT_TRUE(Hero().alive);
        EXPECT_EQ(Hero().position.x, static_cast<float>(entry.x) * 100.0f + 50.0f);
        EXPECT_EQ(Hero().position.y, static_cast<float>(entry.y) * 100.0f + 50.0f);
        EXPECT_EQ(m_world.States().movement.warpCounter, 30);
        ExpectSelectedPolygon();
        // The selection already left 0x7d3a101 at 1; F3 03 does not write it.
        m_world.DrawingEnabled() = true;
    }

    void StartGame()
    {
        // The screen's 2D goes through the documents' host, the cursor's last.
        m_documents = std::make_unique<Client::Tests::SkinDocuments>(std::get<0>(GetParam()).screen,
                                                                     Client::Tests::SkinDocuments::FakeLetters);
        m_manager = std::make_unique<Client::Scenes::SceneManager>(
            [this](Client::Kernel::SceneId /*id*/)
            {
                const Client::Scenes::SceneContext context{.dataRoot = m_dataRoot,
                                                           .textures = m_store,
                                                           .log = m_log,
                                                           .clock = &m_clock,
                                                           .cloth = &m_cloth,
                                                           .input = &m_input,
                                                           .camera = &m_camera,
                                                           .cameraInput = &m_cameraInput,
                                                           .selection = &m_selection,
                                                           .world = &m_world,
                                                           .states = &m_states,
                                                           .gui = m_documents->host.get()};
                auto game = std::make_unique<Client::Scenes::GameScene>(context, nullptr, &m_models,
                                                                        &m_data.items->table, &m_models.TextureSlots(),
                                                                        &*m_data.gates, &*m_data.skills, &*m_data.text);
                m_game = game.get();
                return game;
            },
            m_target, m_clock, m_hooks, m_log);
        const auto started = m_manager->Start(Client::Kernel::SceneId::Game);
        ASSERT_TRUE(started.HasValue()) << started.Error();
    }

    void RunSteps(int count)
    {
        for (int step = 0; step < count; ++step)
        {
            m_clock.Advance(std::chrono::milliseconds(40));
            m_manager->Step(m_input);
            ASSERT_FALSE(m_manager->Failure().has_value()) << *m_manager->Failure();
        }
    }

    [[nodiscard]] Client::Kernel::ActorState& Hero()
    {
        return m_world.Hero();
    }

    void ExpectSelectedPolygon() const
    {
        EXPECT_EQ(m_states.camera.trapezoid.x, SelectedPolygon.x);
        EXPECT_EQ(m_states.camera.trapezoid.y, SelectedPolygon.y);
        EXPECT_FALSE(m_states.camera.trapezoid.everything);
        EXPECT_EQ(m_states.camera.trapezoidLevel.effectiveLevel, 0);
    }

    void ExpectGamePolygon() const
    {
        const PolygonOffsets& offsets = std::get<0>(GetParam()).polygon;
        const EntryProbe& entry = std::get<2>(GetParam());
        const auto& polygon = m_states.camera.trapezoid;
        for (std::size_t corner = 0; corner < offsets.x.size(); ++corner)
        {
            SCOPED_TRACE(corner);
            EXPECT_NEAR(polygon.x[corner], static_cast<float>(entry.x) + 0.5f + offsets.x[corner], 0.00005f);
            EXPECT_NEAR(polygon.y[corner], static_cast<float>(entry.y) + 0.5f + offsets.y[corner], 0.00005f);
        }
        EXPECT_FALSE(polygon.everything);
        EXPECT_EQ(m_states.camera.trapezoidLevel.effectiveLevel, 0);
    }

    void ExpectCompleteFrame() const
    {
        ASSERT_FALSE(m_manager->Failure().has_value()) << *m_manager->Failure();
        ASSERT_FALSE(m_game->Failure().has_value()) << *m_game->Failure();
        EXPECT_FALSE(m_manager->HoldsTheLastFrame());
    }

    Client::Tests::RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeTextureStore m_store;
    Client::Tests::FakeClock m_clock;
    Client::Input::InputState m_input;
    Client::Models::ClothWorld m_cloth{.random = Client::Crt::CrtRandom(0x1234)};
    Client::Kernel::WorldState m_world;
    Client::Tests::WindowPanels m_windowPanels{m_world, m_cloth.random};
    Client::Session::ModuleStates m_states;
    Client::FrontEnd::SelectionState m_selection{m_world, m_world.States().guild};
    Client::Camera::GameCamera m_camera;
    Client::Camera::GameCameraInput m_cameraInput;
    Client::Assets::GameModels m_models;
    Client::Tables::GameData m_data;
    // The F3 03 welcome line (0x4c4b60).
    Client::Tests::LetterMeasure m_letters;
    Client::Tests::RecordingFrameTarget m_target;
    Client::Tests::FakeSceneFrameHooks m_hooks;
    Client::Scenes::GameScene* m_game = nullptr;
    // Before the manager, whose scene closes its documents on the host.
    std::unique_ptr<Client::Tests::SkinDocuments> m_documents;
    std::unique_ptr<Client::Scenes::SceneManager> m_manager;
};

TEST_P(GameSceneViewportTest, TheFirstGameDrawKeepsTheNativeViewportCameraRayAndTrapezoid)
{
    const auto& [viewport, steps, entry] = GetParam();
    ASSERT_NO_FATAL_FAILURE(EnterWorld());
    ASSERT_NO_FATAL_FAILURE(StartGame());
    ASSERT_NO_FATAL_FAILURE(RunSteps(steps));
    EXPECT_EQ(m_cloth.logicSteps, steps);
    EXPECT_EQ(m_world.States().movement.warpCounter, 30 - steps);
    EXPECT_EQ(Hero().seen, steps > 0 && entry.selectedSeen);
    EXPECT_FLOAT_EQ(m_camera.farPlane, SelectionFar);
    ExpectSelectedPolygon();
    ASSERT_FALSE(m_manager->HoldsTheLastFrame());

    m_manager->Render();

    ASSERT_NO_FATAL_FAILURE(ExpectCompleteFrame());
    ASSERT_EQ(m_target.frames.size(), 1u);
    const Client::Tests::RecordedFrame& frame = m_target.frames.front();
    EXPECT_TRUE(frame.presented);
    const Client::Tests::FrameEvent* models = nullptr;
    for (const Client::Tests::FrameEvent& event : frame.events)
    {
        if (event.kind == Client::Tests::FrameEvent::Kind::Models)
        {
            // The new tail flushes several batches; the first keeps the terrain pass.
            if (models == nullptr)
            {
                models = &event;
            }
        }
    }
    ASSERT_NE(models, nullptr);
    ASSERT_TRUE(models->pass.has_value());
    EXPECT_FALSE(models->modelVertices.empty());
    const Client::Render::Pass3D& pass = *models->pass;
    EXPECT_EQ(pass.viewport, DrawnViewportOf(viewport));
    EXPECT_EQ(pass.extendedBelow, viewport.extendedBelow);
    EXPECT_EQ(pass.screen.width, viewport.screen.width);
    EXPECT_EQ(pass.screen.height, viewport.screen.height);
    EXPECT_FLOAT_EQ(pass.farPlane, 2000.0f);
    EXPECT_NEAR(pass.projection[0][0], viewport.projectionX, 0.000001f);
    EXPECT_NEAR(pass.projection[1][1], ProjectionYOf(viewport), 0.000001f);
    EXPECT_EQ(m_cameraInput.hero, Hero().position);
    EXPECT_EQ(m_cameraInput.map, entry.map);
    EXPECT_FLOAT_EQ(m_camera.distance, 1000.0f);
    EXPECT_FLOAT_EQ(m_camera.targetDistance, 1000.0f);
    EXPECT_FLOAT_EQ(m_camera.yaw, -45.0f);
    EXPECT_FLOAT_EQ(m_camera.farPlane, 2000.0f);
    ASSERT_TRUE(m_camera.lastFrameDistance.has_value());
    EXPECT_FLOAT_EQ(*m_camera.lastFrameDistance, 1000.0f);
    ASSERT_TRUE(m_game->MouseRay().has_value());
    const Client::Terrain::TerrainPickingSegment ray = *m_game->MouseRay();
    // 0x635ae0: D=1000, offset (D/√2, -D/√2), height HeroZ+D-150.
    const glm::vec3 cameraOffset = ray.origin - Hero().position;
    EXPECT_NEAR(cameraOffset.x, 707.10678f, 0.003f);
    EXPECT_NEAR(cameraOffset.y, -707.10678f, 0.003f);
    EXPECT_NEAR(cameraOffset.z, 850.0f, 0.003f);
    const glm::vec3 delta = ray.end - ray.origin;
    EXPECT_NEAR(delta.x, viewport.rayDelta.x, 0.01f);
    EXPECT_NEAR(delta.y, viewport.rayDelta.y, 0.01f);
    EXPECT_NEAR(delta.z, viewport.rayDelta.z, 0.01f);
    ExpectGamePolygon();

    // A second draw with no step between is another frame of the original that keeps the camera, the ray and
    // the trapezoid.
    m_manager->Render();
    ASSERT_NO_FATAL_FAILURE(ExpectCompleteFrame());
    ASSERT_EQ(m_target.frames.size(), 2u);
    EXPECT_TRUE(m_target.frames.back().presented);
    EXPECT_EQ(m_cloth.logicSteps, steps);
    EXPECT_EQ(m_game->MouseRay()->origin, ray.origin);
    EXPECT_EQ(m_game->MouseRay()->end, ray.end);
    ExpectGamePolygon();
}

// 0x63733e and 0x63738a: with the inventory open, 0x5bb8d0 gives 450 but the world pass does not follow it (ADR 0031,
// ADR 0032): it is drawn under the windows, at the width it has without them, in Lorencia and Devias; the frame goes on
// to the HUD, which draws the window.
TEST_P(GameSceneViewportTest, TheInventoryDoesNotNarrowTheWorldPass)
{
    const auto& [viewport, steps, entry] = GetParam();
    static_cast<void>(entry);
    ASSERT_NO_FATAL_FAILURE(EnterWorld());
    ASSERT_NO_FATAL_FAILURE(StartGame());
    ASSERT_NO_FATAL_FAILURE(RunSteps(steps));
    m_world.Panels().inventory = 1;

    m_manager->Render();

    ASSERT_NO_FATAL_FAILURE(ExpectCompleteFrame());
    ASSERT_EQ(m_target.frames.size(), 1u);
    const Client::Tests::FrameEvent* models = nullptr;
    for (const Client::Tests::FrameEvent& event : m_target.frames.front().events)
    {
        if (event.kind == Client::Tests::FrameEvent::Kind::Models && models == nullptr)
            models = &event;
    }
    ASSERT_NE(models, nullptr);
    ASSERT_TRUE(models->pass.has_value());
    const Client::Render::Pass3D& pass = *models->pass;
    EXPECT_NEAR(pass.projection[1][1], ProjectionYOf(viewport), 0.000001f);
    EXPECT_EQ(pass.viewport, DrawnViewportOf(viewport));
    EXPECT_NEAR(pass.projection[0][0], viewport.projectionX, 0.000001f);
}

// 0x5ac120 with Item.bmd's models (P-C70): with the inventory open, the weapon of slot 0 and the shield of the first
// cell go in their own model batch, after the world's and a 2D close, with the full screen, the 1° perspective with
// 20 and 2000 and the view at identity; the vertices end up in front of the UI camera, 200 from it (0.1 of the way to
// −2000). On an anchored screen (ADR 0031) that screen is the right canvas's area, in its place, for both items: the
// weapon's 2D close keeps the canvas.
TEST_P(GameSceneViewportTest, TheInventoryItemsGoInTheUiPassAfterTheWorld)
{
    const auto& [viewport, steps, entry] = GetParam();
    static_cast<void>(entry);
    ASSERT_NO_FATAL_FAILURE(EnterWorld());
    ASSERT_NO_FATAL_FAILURE(StartGame());
    ASSERT_NO_FATAL_FAILURE(RunSteps(steps));
    m_world.Panels().inventory = 1;
    Client::Kernel::ItemState& weapon = m_world.OwnCharacter().equipment[0];
    weapon.id = 0x0000;
    weapon.occupied = 1;
    Client::Kernel::ItemState& shield = m_world.Inventory().cells[0];
    shield.id = 0x0c00;
    shield.occupied = 1;

    m_manager->Render();

    ASSERT_NO_FATAL_FAILURE(ExpectCompleteFrame());
    ASSERT_EQ(m_target.frames.size(), 1u);
    const std::vector<Client::Tests::FrameEvent>& events = m_target.frames.front().events;
    std::vector<std::size_t> models;
    for (std::size_t index = 0; index < events.size(); ++index)
    {
        if (events[index].kind == Client::Tests::FrameEvent::Kind::Models)
            models.push_back(index);
    }
    ASSERT_GE(models.size(), 2u);
    const std::size_t ui = models.back();
    ASSERT_GT(ui, 0u);
    EXPECT_EQ(events[ui - 1].kind, Client::Tests::FrameEvent::Kind::Flush);
    ASSERT_TRUE(events[ui].pass.has_value());
    const Client::Render::Pass3D& pass = *events[ui].pass;
    const Client::Render::CanvasTransform right =
        Client::Render::ScreenLayout::For(viewport.screen).Transform(Client::Render::Canvas::Right);
    const glm::vec2 shift = right.GlShift();
    EXPECT_EQ(pass.viewport,
              glm::ivec4(static_cast<int>(shift.x), static_cast<int>(shift.y), right.area.width, right.area.height));
    const float aspect = static_cast<float>(static_cast<double>(right.area.width) / right.area.height);
    EXPECT_EQ(pass.projection, Client::Math::RoundedPerspective(glm::radians(1.0f), aspect, 20.0f, 2000.0f));
    EXPECT_EQ(pass.view, glm::mat4(1.0f));
    ASSERT_FALSE(events[ui].modelVertices.empty());
    for (const Client::Render::ModelVertex& vertex : events[ui].modelVertices)
    {
        EXPECT_GT(vertex.position.z, -205.0f);
        EXPECT_LT(vertex.position.z, -195.0f);
    }
}

// The render scale's mark: the world pass is the scene; the HUD and the inventory's 3D items come after it, in the
// interface, at the window's size (MuMain's EndSceneGeometry).
TEST_P(GameSceneViewportTest, TheGameMarksTheSceneBetweenTheWorldAndTheInterface)
{
    const auto& [viewport, steps, entry] = GetParam();
    static_cast<void>(viewport);
    static_cast<void>(entry);
    ASSERT_NO_FATAL_FAILURE(EnterWorld());
    ASSERT_NO_FATAL_FAILURE(StartGame());
    ASSERT_NO_FATAL_FAILURE(RunSteps(steps));
    m_world.Panels().inventory = 1;
    Client::Kernel::ItemState& weapon = m_world.OwnCharacter().equipment[0];
    weapon.id = 0x0000;
    weapon.occupied = 1;

    m_manager->Render();

    ASSERT_NO_FATAL_FAILURE(ExpectCompleteFrame());
    ASSERT_EQ(m_target.frames.size(), 1u);
    const Client::Tests::RecordedFrame& frame = m_target.frames.front();
    ASSERT_TRUE(frame.sceneEnd.has_value());
    using Kind = Client::Tests::FrameEvent::Kind;
    const auto marked = static_cast<std::ptrdiff_t>(*frame.sceneEnd);
    const auto firstOnTop = frame.events.begin() + marked;
    EXPECT_TRUE(std::ranges::any_of(frame.events.begin(), firstOnTop,
                                    [](const auto& event) { return event.kind == Kind::Models; }));
    EXPECT_TRUE(std::ranges::none_of(frame.events.begin(), firstOnTop,
                                     [](const auto& event) { return event.kind == Kind::Text; }));
    EXPECT_TRUE(std::ranges::none_of(firstOnTop, frame.events.end(),
                                     [](const auto& event) { return event.kind == Kind::World; }));
    EXPECT_TRUE(std::ranges::any_of(firstOnTop, frame.events.end(),
                                    [](const auto& event) { return event.kind == Kind::GuiFlush; }));
    EXPECT_TRUE(std::ranges::any_of(firstOnTop, frame.events.end(),
                                    [](const auto& event) { return event.kind == Kind::Models; }));
}

TEST_P(GameSceneViewportTest, TheWaitRetainsThePresentedFrameUntilTheCounterReachesThirty)
{
    const auto& [viewport, steps, entry] = GetParam();
    static_cast<void>(viewport);
    static_cast<void>(entry);
    ASSERT_NO_FATAL_FAILURE(EnterWorld());
    m_world.States().movement.warpCounter = 31 + steps;
    ASSERT_NO_FATAL_FAILURE(StartGame());
    // The image already presented belongs to the previous frame; the held game does not start another.
    static_cast<void>(m_target.BeginFrame(m_clock.Now()));
    m_target.Present();
    ASSERT_NO_FATAL_FAILURE(RunSteps(steps));
    EXPECT_EQ(m_world.States().movement.warpCounter, 31);
    EXPECT_EQ(m_cloth.logicSteps, steps);
    EXPECT_TRUE(m_manager->HoldsTheLastFrame());
    const std::uint32_t random = m_cloth.random.State();
    EXPECT_TRUE(m_manager->HoldsTheLastFrame());
    EXPECT_EQ(m_cloth.random.State(), random) << "PrepareFrame se consulta una vez por frame";
    ASSERT_EQ(m_target.frames.size(), 1u);
    EXPECT_TRUE(m_target.frames.front().presented);
    EXPECT_FALSE(m_game->MouseRay().has_value());
    EXPECT_FLOAT_EQ(m_camera.farPlane, SelectionFar);
    ExpectSelectedPolygon();

    ASSERT_NO_FATAL_FAILURE(RunSteps(1));
    EXPECT_EQ(m_world.States().movement.warpCounter, 30);
    EXPECT_EQ(m_cloth.logicSteps, steps + 1);
    ASSERT_FALSE(m_manager->HoldsTheLastFrame());
    m_manager->Render();

    ASSERT_NO_FATAL_FAILURE(ExpectCompleteFrame());
    ASSERT_EQ(m_target.frames.size(), 2u);
    EXPECT_TRUE(m_target.frames.front().presented);
    EXPECT_TRUE(m_target.frames.back().presented);
    EXPECT_TRUE(m_game->MouseRay().has_value());
    ExpectGamePolygon();
}

std::string ViewportCaseName(const ::testing::TestParamInfo<ViewportCase>& parameter)
{
    const auto& [viewport, steps, entry] = parameter.param;
    return std::string(entry.name) + "_" + std::string(viewport.name) + "_Steps" + std::to_string(steps);
}

INSTANTIATE_TEST_SUITE_P(ReferenceMaps, GameSceneViewportTest,
                         ::testing::Combine(::testing::ValuesIn(Viewports), ::testing::Values(0, 1, 3),
                                            ::testing::ValuesIn(Entries)),
                         ViewportCaseName);
} // namespace
