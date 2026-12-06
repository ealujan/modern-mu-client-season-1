#pragma once

#include "Session/ModuleStates.h"
#include "Maps/MapId.h"
#include "Session/ServerSession.h"
#include "Network/Xor32Packet.h"
#include "Kernel/ActorState.h"
#include "Scenes/SceneManager.h"
#include "Scenes/CharacterSelectScene.h"
#include "Scenes/WorldLoadingScene.h"
#include "Scenes/IScene.h"
#include "Kernel/SceneId.h"
#include "FrontEnd/SessionState.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Input/InputState.h"
#include "Network/PacketSerials.h"
#include "Models/Cloth.h"
#include "Tables/GameData.h"
#include "Scenes/LoadingScene.h"
#include "Assets/FaunaModels.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Assets/GameModels.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Kernel/PacingControl.h"
#include "Kernel/PacingMode.h"
#include "Camera/GameCamera.h"
#include "support/Bytes.h"
#include "support/FakeClock.h"
#include "support/FakeSceneFrameHooks.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/LentWorld.h"
#include "support/LetterMeasure.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/SessionHarness.h"
#include "support/TestGameServer.h"
#include "support/WindowPanels.h"
#include "CastleSiege/CastleSiegeState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Real data, models, scene and application. Only transport, clock and GPU are declared fakes.
// Every large pool lives on the heap: it also runs with Windows' default stack.
namespace Client::Tests::T16
{
inline constexpr std::uint8_t HomeX = 135;
inline constexpr std::uint8_t HomeY = 125;
inline constexpr auto FrameTime = std::chrono::milliseconds{47};

// Boundaries of the real transition, not kernel successes. ASM: 06/08, H2 T12–T16.
inline std::string_view TeleportBoundary(int map)
{
    if (map == 5)
        return "Data\\World6\\TerrainHeight.OZB no está";
    if (map == 35)
        return "Data\\World36\\EncTerrain36.att no está";
    // 0x4c7b34..0x4c7b68 already rearms the commands, dresses the hero and turns its helpers off on entering/leaving
    // 18..23.
    return {};
}

class SceneTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        if (HasFatalFailure())
            return;
        auto data = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(data.HasValue()) << data.Error();
        m_data = std::move(data).Value();
        m_world->LendStepTime(m_pacing.time);
        // The same initializers as WinMain and loading advance 1, without inventing the BMD offset.
        Actors::Drawing::InitializeGameItemRenderState(m_world->States().itemRender, m_cloth->random);
        Scenes::LoadingScene loading(Context(), m_models.get());
        const auto entered = loading.Enter();
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        loading.Step(m_input);
        ASSERT_FALSE(loading.WantsToQuit());
        ASSERT_EQ(loading.Progress(), 1);
        ASSERT_GT(m_models->Count(), 0u);
        ASSERT_TRUE(m_states->assets.fauna.PrefixOffset().has_value());
        loading.Leave();
        m_world->OwnCharacter().ClearEquipmentForEntry();
        m_resources.emplace(Resources());
        m_online = std::make_unique<LoggedInSession>(&*m_resources);
        ASSERT_NO_FATAL_FAILURE(m_online->LogIn());
        ReceiveEntry();
        ASSERT_EQ(m_online->session.State(), FrontEnd::SessionState::InWorld);
        m_online->socket.sent.clear();
    }

    Kernel::WorldEntryResources Resources()
    {
        Kernel::WorldEntryResources resources{*m_world,           *m_selection,  m_dataRoot, *m_cloth,
                                              m_camera,           m_cameraInput, *m_models,  &m_data->items->table,
                                              &*m_data->itemSets, m_log,         &m_clock};
        // The welcome line of the F3 03 and of the map-changing 1C (0x4c4b60 and 0x4c7c4e).
        resources.textMeasure = &m_letters;
        resources.texts = &*m_data->text;
        resources.states = m_states.get();
        return resources;
    }

    void Receive(std::vector<std::byte> plain, bool encrypted = true)
    {
        m_online->socket.reads = {encrypted ? FromTheGameServer(plain, m_incoming) : std::move(plain)};
        if (m_manager)
        {
            m_manager->Poll();
            m_pollFailure = m_manager->Failure();
            return;
        }
        const auto polled = m_online->session.Poll();
        m_pollFailure = polled.HasValue() ? std::nullopt : std::optional{polled.Error()};
    }

    void ReceiveEntry()
    {
        constexpr std::size_t EntrySize = 0x34;
        std::vector<std::byte> reply(EntrySize);
        reply[0] = std::byte{0xc1};
        reply[1] = std::byte{EntrySize};
        reply[2] = std::byte{0xf3};
        reply[3] = std::byte{3};
        reply[4] = std::byte{HomeX};
        reply[5] = std::byte{HomeY};
        Receive(std::move(reply));
    }

    void Teleport(std::uint8_t map, std::uint8_t x = HomeX, std::uint8_t y = HomeY, std::uint8_t gate = 1)
    {
        Receive(Bytes({0xc1, 8, 0x1c, gate, map, x, y, 1}));
    }

    void Regen(std::uint8_t map, std::uint8_t x = HomeX, std::uint8_t y = HomeY)
    {
        constexpr std::size_t RegenSize = 24;
        std::vector<std::byte> reply(RegenSize);
        reply[0] = std::byte{0xc1};
        reply[1] = std::byte{RegenSize};
        reply[2] = std::byte{0xf3};
        reply[3] = std::byte{4};
        reply[4] = std::byte{x};
        reply[5] = std::byte{y};
        reply[6] = std::byte{map};
        reply[8] = std::byte{70};
        reply[10] = std::byte{80};
        reply[12] = std::byte{90};
        Receive(std::move(reply));
    }

    Scenes::SceneContext Context()
    {
        return {.dataRoot = m_dataRoot,
                .textures = m_textures,
                .log = m_log,
                .clock = &m_clock,
                .cloth = m_cloth.get(),
                .input = &m_input,
                .pacing = &m_pacing,
                .camera = &m_camera,
                .cameraInput = &m_cameraInput,
                .selection = m_selection.get(),
                .world = m_world.get(),
                .states = m_states.get()};
    }

    std::unique_ptr<Scenes::GameScene> MakeGame()
    {
        return std::make_unique<Scenes::GameScene>(Context(), &m_online->session, m_models.get(), &m_data->items->table,
                                                   &m_models->TextureSlots(), &*m_data->gates, &*m_data->skills);
    }

    std::unique_ptr<Scenes::IScene> MakeScene(Kernel::SceneId id)
    {
        m_scene = nullptr;
        if (id == Kernel::SceneId::CharacterSelect)
            return std::make_unique<Scenes::CharacterSelectScene>(Context(), *m_data, *m_models, &m_online->session,
                                                                  &m_models->TextureSlots());
        if (id == Kernel::SceneId::WorldLoading)
            return std::make_unique<Scenes::WorldLoadingScene>(Context());
        if (id != Kernel::SceneId::Game)
            return nullptr;
        auto scene = MakeGame();
        m_scene = scene.get();
        return scene;
    }

    // Class 0's siege panel that the 30 builds (0x412140), hidden as Tab leaves it (0x40f6d0): visible, the HUD stops
    // in its draw (0x40f850, the minimap with the characters, from CL9.5; GameHudTest tests it).
    void HideTheSiegePanel()
    {
        if (m_world->States().castleSiege.siegePanelKind == std::uint8_t{0})
            m_world->States().castleSiege.siegePanel.visible = 0;
    }

    void OpenScene()
    {
        m_ownedScene = MakeGame();
        m_scene = m_ownedScene.get();
        ASSERT_TRUE(m_scene->Enter().HasValue());
    }

    void OpenManagedScene()
    {
        m_hooks.pollNetwork = [this]() { return m_online->session.Poll(); };
        m_hooks.takeSceneOrder = [this]() { return std::exchange(m_world->OrderedScene(), std::nullopt); };
        m_manager = std::make_unique<Scenes::SceneManager>([this](Kernel::SceneId id) { return MakeScene(id); },
                                                           m_target, m_clock, m_hooks, m_log);
        ASSERT_TRUE(m_manager->Start(Kernel::SceneId::Game).HasValue());
    }

    void Step()
    {
        if (m_manager)
            m_manager->Step(m_input);
        else
            m_scene->Step(m_input);
        m_input.ConsumeEdges();
        m_clock.Advance(FrameTime);
    }

    void Draw()
    {
        if (m_manager)
        {
            if (!m_manager->HoldsTheLastFrame())
                m_manager->Render(0);
            return;
        }
        m_scene->PrepareFrame();
        if (m_scene->HoldsTheLastFrame())
            return;
        auto& canvas = m_target.BeginFrame(m_clock.Now());
        m_scene->Render(canvas, 0);
        m_target.Present();
    }

    void DrawCompleteFrame()
    {
        const auto before = m_target.frames.size();
        if (m_manager)
        {
            ASSERT_FALSE(m_manager->HoldsTheLastFrame()) << m_manager->Failure().value_or("");
        }
        Draw();
        if (!m_manager)
        {
            ASSERT_FALSE(m_scene->HoldsTheLastFrame());
        }
        ASSERT_EQ(m_target.frames.size(), before + 1);
        const auto& frame = m_target.frames[before];
        EXPECT_TRUE(frame.presented);
        EXPECT_EQ(frame.clock, m_clock.Now());
        const bool selection = m_manager && m_manager->Current() == Kernel::SceneId::CharacterSelect;
        EXPECT_TRUE(std::ranges::any_of(frame.events,
                                        [selection](const auto& event)
                                        {
                                            return selection ? event.kind == FrameEvent::Kind::World && event.pass &&
                                                                   event.world.map == 54
                                                             : event.kind == FrameEvent::Kind::Models && event.pass &&
                                                                   !event.modelVertices.empty();
                                        }))
            << "mapa=" << Client::Maps::Number(m_world->CurrentMap()) << " nuevo frame=" << before;
        if (m_manager)
        {
            ASSERT_FALSE(m_manager->Failure().has_value()) << *m_manager->Failure();
        }
        else
        {
            ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
        }
    }

    Kernel::ActorState& Hero()
    {
        return m_world->Hero();
    }

    GameServerReceived Sent()
    {
        auto received = AsTheGameServerReceives(m_online->socket.sent, m_outgoing);
        m_online->socket.sent.clear();
        for (auto& packet : received.packets)
            packet = Network::Xor32Decode(std::move(packet));
        return received;
    }

    RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    FakeTextureStore m_textures;
    FakeClock m_clock;
    std::unique_ptr<Models::ClothWorld> m_cloth = std::make_unique<Models::ClothWorld>();
    std::unique_ptr<Kernel::WorldState> m_world = Client::Tests::LentWorld();
    WindowPanels m_windowPanels{*m_world, m_cloth->random};
    std::unique_ptr<Session::ModuleStates> m_states = std::make_unique<Session::ModuleStates>();
    std::unique_ptr<FrontEnd::SelectionState> m_selection =
        std::make_unique<FrontEnd::SelectionState>(*m_world, m_world->States().guild);
    std::unique_ptr<Assets::GameModels> m_models = std::make_unique<Assets::GameModels>();
    // The app's pace and time base (ADR 0030), lent to the world: Smooth at 25 steps, the decoupled pace these tests
    // were written for, which leaves with the cleanup PR after the flip (plan #704, Task 10).
    Kernel::PacingControl m_pacing{.mode = Kernel::PacingMode::Smooth};
    Camera::GameCamera m_camera;
    Camera::GameCameraInput m_cameraInput;
    Input::InputState m_input;
    std::optional<Tables::GameData> m_data;
    LetterMeasure m_letters;
    std::optional<std::string> m_pollFailure;
    Network::PacketSerials m_incoming;
    Network::PacketSerials m_outgoing;
    // What the session applies to, as App::GameClient's.
    std::optional<Kernel::WorldEntryResources> m_resources;
    std::unique_ptr<LoggedInSession> m_online;
    RecordingFrameTarget m_target;
    std::unique_ptr<Scenes::GameScene> m_ownedScene;
    Scenes::GameScene* m_scene = nullptr;
    FakeSceneFrameHooks m_hooks;
    std::unique_ptr<Scenes::SceneManager> m_manager;
};
} // namespace Client::Tests::T16
