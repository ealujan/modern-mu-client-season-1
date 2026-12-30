#include "App/GameClient.h"

#include "Maps/MapId.h"
#include "Scenes/ILoopClient.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/LocalTime.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/TextCodec.h"
#include "Diagnostics/CrashReporter.h"
#include "Gui/GuiDevTools.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/SceneId.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Ui/GameKeys.h"
#include "support/BlackScreenReader.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/UiInput.h"
#include "support/LetterMeasure.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingMusicStream.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ScenePrinters.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#include <algorithm>

namespace Client::App
{
namespace
{
constexpr Core::PixelSize Screen{.width = 640, .height = 480};
constexpr Core::PixelSize FullHd{.width = 1920, .height = 1080};

TEST(GameExitTest, NothingToReportKeepsTheLoopRunning)
{
    EXPECT_FALSE(GameExitOf({}, {}, {}, false, false).has_value());
}

TEST(GameExitTest, TheFirstReasonInMainsOrderWins)
{
    EXPECT_EQ(GameExitOf("data", "scene", "selection", true, true)->kind, GameExitKind::DataError);
    EXPECT_EQ(GameExitOf({}, "scene", "selection", true, true)->kind, GameExitKind::SceneFailure);
    EXPECT_EQ(GameExitOf({}, {}, "selection", true, true)->kind, GameExitKind::SelectionFailure);
    EXPECT_EQ(GameExitOf({}, {}, {}, true, true)->kind, GameExitKind::ServerOrder);
    EXPECT_EQ(GameExitOf({}, {}, {}, false, true)->kind, GameExitKind::PlayerQuit);
}

TEST(GameExitTest, AFailureCarriesItsMessage)
{
    EXPECT_EQ(GameExitOf("Data\\Local\\Text.bmd", {}, {}, false, false)->message, "Data\\Local\\Text.bmd");
    EXPECT_EQ(GameExitOf({}, "scene", {}, false, false)->message, "scene");
    EXPECT_EQ(GameExitOf({}, {}, "selection", false, false)->message, "selection");
}

class GameClientTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        ASSERT_NO_FATAL_FAILURE(GoldenDataTest::SetUp());
        auto data = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(data.HasValue()) << data.Error();
        m_data = std::make_unique<Tables::GameData>(std::move(data).Value());
    }

    // One frame as GameLoop runs it with one step, then the clock moves 40 ms.
    void RunFrame(GameClient& client)
    {
        Scenes::ILoopClient& loop = client.Loop();
        loop.Poll();
        loop.Step(m_input);
        m_input.ConsumeEdges();
        static_cast<void>(loop.TakeTheSceneChange());
        if (!loop.HoldsTheLastFrame())
        {
            loop.Render();
        }
        loop.FinishTheLoop();
        m_clock.Advance(std::chrono::milliseconds{40});
    }

    std::unique_ptr<Tables::GameData> m_data;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Info};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_textures;
    Tests::RecordingFrameTarget m_frame{Screen};
    Tests::LetterMeasure m_measure;
    Tests::BlackScreenReader m_screenReader;
    Input::InputState m_input;
    GameClientDevices m_devices{.frame = m_frame,
                                .textures = m_textures,
                                .textMeasure = m_measure,
                                .screenReader = m_screenReader,
                                .clock = m_clock,
                                .log = m_log,
                                .input = m_input,
                                .screen = [] { return Screen; },
                                .localTime = []() -> Core::Expected<Core::LocalTime, std::string>
                                { return Core::LocalTime{}; }};
};

TEST_F(GameClientTest, RunsWithoutAServer)
{
    GameClient client(
        *m_data, m_devices,
        GameClientOptions{
            .dataRoot = m_dataRoot, .version = "0.0.0", .crtSeed = 1, .loginSeed = [] { return std::uint32_t{1}; }},
        std::nullopt);
    const auto started = client.Start();
    ASSERT_TRUE(started.HasValue()) << started.Error();
    for (int frame = 0; frame < 3; ++frame)
    {
        RunFrame(client);
    }
    EXPECT_TRUE(client.CurrentScene().has_value());
    EXPECT_EQ(client.Session(), nullptr);
    EXPECT_FALSE(client.Exit().has_value());
}

// ADR 0030: each step advances the pace's time base once, so a hidden counter at 60 counts 5 steps in 12.
TEST_F(GameClientTest, EachStepAdvancesTheTimeBase)
{
    GameClient client(
        *m_data, m_devices,
        GameClientOptions{
            .dataRoot = m_dataRoot, .version = "0.0.0", .crtSeed = 1, .loginSeed = [] { return std::uint32_t{1}; }},
        std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    EXPECT_EQ(&client.World().Time(), &client.Time()) << "the world lends the app's time base";
    std::vector<bool> references;
    for (int frame = 0; frame < 5; ++frame)
    {
        RunFrame(client);
        references.push_back(client.Time().ReferenceStep());
    }
    EXPECT_EQ(references, (std::vector<bool>{false, false, true, false, true}));
}

// ADR 0032: the client runs the logic at 60 steps a second; the tests that compare with the VM traces ask for the
// original's 25.
TEST_F(GameClientTest, TheLogicRunsSixtyStepsPerSecondUnlessTheOptionsSayOtherwise)
{
    for (const auto& [options, rate] :
         {std::pair{GameClientOptions{}, Kernel::StepRate::Sixty},
          std::pair{GameClientOptions{.stepRate = Kernel::StepRate::Original}, Kernel::StepRate::Original}})
    {
        GameClientOptions given = options;
        given.dataRoot = m_dataRoot;
        given.version = "0.0.0";
        given.crtSeed = 1;
        given.loginSeed = [] { return std::uint32_t{1}; };
        GameClient client(*m_data, m_devices, std::move(given), std::nullopt);
        EXPECT_EQ(client.Time().StepsPerSecond(), rate);
    }
}

// 0x63835d..0x6384f5: the frame's glClear takes the map's color: Icarus's, Kalima's, and black in the rest.
TEST_F(GameClientTest, TheFrameClearsWithTheMapsColor)
{
    GameClient client(
        *m_data, m_devices,
        GameClientOptions{
            .dataRoot = m_dataRoot, .version = "0.0.0", .crtSeed = 1, .loginSeed = [] { return std::uint32_t{1}; }},
        std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    Scenes::ILoopClient& loop = client.Loop();
    const auto background = [&](std::int32_t map)
    {
        client.World().CurrentMap() = Client::Maps::MapId{map};
        loop.Render();
        return m_frame.frames.back().background;
    };
    EXPECT_EQ(background(0), (glm::vec3{0.0f, 0.0f, 0.0f}));
    EXPECT_EQ(background(10), (glm::vec3{0.01171875f, 0.09765625f, 0.171875f}));
    EXPECT_EQ(background(24), (glm::vec3{0.1171875f, 0.15625f, 0.15625f}));
    EXPECT_EQ(background(36), (glm::vec3{0.1171875f, 0.15625f, 0.15625f}));
    EXPECT_EQ(background(30), (glm::vec3{0.0f, 0.0f, 0.0f}));
}

// 0x6385aa..0x6385e1 (P-C110): with the screenshot requested and the scene holding its frame (the login before its
// first step, 0x6350b0), the frame is cleared and read without the scene's draw or the swap, and the game goes on.
TEST_F(GameClientTest, AHeldFrameWithTheScreenshotRequestedIsReadWithoutThePresent)
{
    const Tests::TemporaryFolder folder{"held-screenshot"};
    const GameClientOptions options{.dataRoot = m_dataRoot,
                                    .version = "0.0.0",
                                    .crtSeed = 1,
                                    .loginSeed = [] { return std::uint32_t{1}; },
                                    .screenshotFolder = folder.Path()};
    // One frame up to the draw; whether the scene held it. `tap` presses Print Screen before the step.
    const auto frameUpToTheDraw = [this](Scenes::ILoopClient& loop, bool tap)
    {
        loop.Poll();
        if (tap)
        {
            Tests::TapKey(m_input, Input::Key::PrintScreen);
        }
        loop.Step(m_input);
        m_input.ConsumeEdges();
        static_cast<void>(loop.TakeTheSceneChange());
        const bool held = loop.HoldsTheLastFrame();
        if (!held)
        {
            loop.Render();
        }
        return held;
    };
    // The first frame a scene holds, without the request.
    int heldFrame = -1;
    {
        GameClient client(*m_data, m_devices, options, std::nullopt);
        ASSERT_TRUE(client.Start().HasValue());
        for (int frame = 0; frame < 200 && heldFrame < 0; ++frame)
        {
            if (frameUpToTheDraw(client.Loop(), false))
            {
                heldFrame = frame;
            }
            client.Loop().FinishTheLoop();
            m_clock.Advance(std::chrono::milliseconds{40});
        }
        ASSERT_GE(heldFrame, 0) << "ninguna escena retuvo su frame";
        EXPECT_EQ(m_screenReader.reads, 0);
    }
    GameClient client(*m_data, m_devices, options, std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    Scenes::ILoopClient& loop = client.Loop();
    for (int frame = 0; frame < heldFrame; ++frame)
    {
        ASSERT_FALSE(frameUpToTheDraw(loop, false)) << frame;
        loop.FinishTheLoop();
        m_clock.Advance(std::chrono::milliseconds{40});
    }
    const std::size_t frames = m_frame.frames.size();
    ASSERT_TRUE(frameUpToTheDraw(loop, true));
    EXPECT_EQ(m_frame.frames.size(), frames);
    loop.FinishTheLoop();

    EXPECT_EQ(m_screenReader.reads, 1);
    ASSERT_EQ(m_frame.frames.size(), frames + 1);
    EXPECT_FALSE(m_frame.frames.back().presented);
    EXPECT_TRUE(m_frame.frames.back().discarded);
    // Only the two ends of the screenshot's read (flushModels and flushSprites): the scene drew nothing.
    for (const Tests::FrameEvent& event : m_frame.frames.back().events)
    {
        EXPECT_TRUE(event.kind == Tests::FrameEvent::Kind::Flush || event.kind == Tests::FrameEvent::Kind::Models);
        EXPECT_TRUE(event.modelVertices.empty());
    }
    EXPECT_FALSE(client.Exit().has_value());
    m_clock.Advance(std::chrono::milliseconds{40});
    RunFrame(client);
    EXPECT_FALSE(client.Exit().has_value());
    EXPECT_EQ(m_screenReader.reads, 1);
}

// Whether a crash may be uploaded follows the scene: not in the login, and again once the scene after it is made.
TEST_F(GameClientTest, SendingFollowsTheScene)
{
    class RecordingReporter final : public Diagnostics::ICrashReporter
    {
    public:
        void AllowSending(bool allowed) override
        {
            calls.push_back(allowed);
        }

        std::vector<bool> calls;
    };
    RecordingReporter reporter;
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; },
                                        .crashReporter = &reporter},
                      std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    EXPECT_EQ(reporter.calls, (std::vector<bool>{true}));

    for (int frame = 0; frame < 200 && client.CurrentScene() != Kernel::SceneId::Login; ++frame)
    {
        RunFrame(client);
    }
    ASSERT_EQ(client.CurrentScene(), Kernel::SceneId::Login);
    EXPECT_EQ(reporter.calls, (std::vector<bool>{true, false}));

    client.World().OrderedScene() = Kernel::SceneId::CharacterSelect;
    RunFrame(client);

    EXPECT_EQ(reporter.calls, (std::vector<bool>{true, false, true}));
}

// 0x4b32be: a map the original does not survive sends WM_DESTROY in the middle of the frame (0x5f91bb, Q-C180), which
// blocks the music for good (0x4acfd3); the frame jumps over the ambience and the music (0x6381ac).
// [Audio] Volume and [Video] ItemGlow, which the options panel saves, are what the game's UI starts with.
TEST_F(GameClientTest, TheGameStartsWithTheConfigsVolume)
{
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .volume = 7,
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; }},
                      std::nullopt);

    EXPECT_EQ(client.World().GameUi().volume, 7);
}

TEST_F(GameClientTest, TheGameStartsWithTheConfigsItemGlow)
{
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .itemGlow = 1,
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; }},
                      std::nullopt);

    EXPECT_EQ(client.World().GameUi().glowDetail, 1);
}

TEST_F(GameClientTest, TheWorldHasTheConfigsTextEncodings)
{
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .encodings = {.server = Core::TextEncoding::Windows1251,
                                                      .data = Core::TextEncoding::Windows1250},
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; }},
                      std::nullopt);
    EXPECT_EQ(client.World().Encodings().server, Core::TextEncoding::Windows1251);
    EXPECT_EQ(client.World().Encodings().data, Core::TextEncoding::Windows1250);
    EXPECT_EQ(client.World().OldWindows().fieldEncoding, Core::TextEncoding::Windows1251);
    client.World().ChatInput().message.text.Type("ж");
    EXPECT_EQ(client.World().ChatInput().message.text.Encoded(), "\xe6");
}

TEST_F(GameClientTest, ADataErrorBlocksTheMusic)
{
    Tests::RecordingMusicStream stream;
    m_devices.music = &stream;
    GameClient client(
        *m_data, m_devices,
        GameClientOptions{
            .dataRoot = m_dataRoot, .version = "0.0.0", .crtSeed = 1, .loginSeed = [] { return std::uint32_t{1}; }},
        std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    RunFrame(client);
    client.World().FatalDataMessage() = "Data\\World6\\TerrainHeight.OZB";

    RunFrame(client);
    stream.played.clear();
    client.World().Music().Play("Music\\Mutheme.mp3");

    EXPECT_TRUE(stream.played.empty());
    ASSERT_TRUE(client.Exit().has_value());
    EXPECT_EQ(client.Exit()->kind, GameExitKind::DataError);
}
// A development build's skin keys come before the scene's: F12 shows RmlUi's debugger on the last window drawn, and
// Ctrl+R reads every open window again and takes R's latch, so the repair key (R alone, GameUi) sees no press.
TEST_F(GameClientTest, F12AndCtrlRGoToTheSkinToolsBeforeTheScene)
{
    Render::GuiDrawList list;
    const Gui::FolderSkinFiles skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    auto host = Gui::GuiHost::Create(
        Gui::GuiServices{
            .textures = m_textures, .clock = m_clock, .log = m_log, .dataRoot = m_dataRoot, .skins = skins},
        Screen);
    ASSERT_TRUE(host.HasValue()) << host.Error();
    Gui::GuiDevTools tools(*host.Value(), skins, m_clock, m_log);
    m_devices.gui = host.Value().get();
    m_devices.guiTools = &tools;
    GameClient client(
        *m_data, m_devices,
        GameClientOptions{
            .dataRoot = m_dataRoot, .version = "0.0.0", .crtSeed = 1, .loginSeed = [] { return std::uint32_t{1}; }},
        std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    const auto window = host.Value()->OpenDocument("plain.rml");
    ASSERT_TRUE(window.HasValue()) << window.Error();
    const auto draw = [&]
    {
        list.ClearCommands();
        host.Value()->Update();
        host.Value()->Render(window.Value(), Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Center), list);
        return list.Commands().size();
    };
    const std::size_t alone = draw();

    Tests::PressKey(m_input, Input::Key::F12);
    RunFrame(client);
    const std::size_t withTheDebugger = draw();
    Tests::PressKey(m_input, Input::Key::CtrlLeft);
    Tests::PressKey(m_input, Input::Key::R);
    RunFrame(client);

    EXPECT_GT(withTheDebugger, alone);
    EXPECT_FALSE(Ui::KeyEdge(client.World().GameUi(), m_input, Ui::Letter('R')));
    EXPECT_TRUE(std::ranges::any_of(m_sink.lines, [](const std::string& line)
                                    { return line.find("read again") != std::string::npos; }));
}

// A new interface size at the same window size lays the GUI's windows out again before the next step reads the mouse,
// as a new size does. At 150 % the Hud of 1920 × 1080 grows from 1,280 × 960 at (320, 120) to 1,440 × 1,080 at (240,
// 0): (300, 60) is on the document only then.
TEST_F(GameClientTest, TheGuiFollowsANewInterfaceSize)
{
    m_devices.screen = [] { return FullHd; };
    const Gui::FolderSkinFiles skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    auto host = Gui::GuiHost::Create(
        Gui::GuiServices{
            .textures = m_textures, .clock = m_clock, .log = m_log, .dataRoot = m_dataRoot, .skins = skins},
        FullHd);
    ASSERT_TRUE(host.HasValue()) << host.Error();
    m_devices.gui = host.Value().get();
    GameClient client(
        *m_data, m_devices,
        GameClientOptions{
            .dataRoot = m_dataRoot, .version = "0.0.0", .crtSeed = 1, .loginSeed = [] { return std::uint32_t{1}; }},
        std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    RunFrame(client);
    const auto window = host.Value()->OpenDocument("plain.rml");
    ASSERT_TRUE(window.HasValue()) << window.Error();
    host.Value()->Place(window.Value(), Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud));
    ASSERT_FALSE(host.Value()->MouseMove({300.0f, 60.0f}));
    const Tests::ScopedInterfaceScale larger(150);

    RunFrame(client);

    EXPECT_TRUE(host.Value()->MouseButton(Input::MouseButton::Left, true));
}
} // namespace
} // namespace Client::App
