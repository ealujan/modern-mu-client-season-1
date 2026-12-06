#include "App/GameClient.h"

#include "Maps/MapId.h"
#include "Scenes/ILoopClient.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/LocalTime.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Kernel/PacingMode.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Tables/GameData.h"
#include "support/BlackScreenReader.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/UiInput.h"
#include "support/LetterMeasure.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingMusicStream.h"
#include "support/RecordingSink.h"
#include "support/ScenePrinters.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace Client::App
{
namespace
{
constexpr Core::PixelSize Screen{.width = 640, .height = 480};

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
            loop.Render(0.0f);
        }
        loop.FinishTheLoop();
        m_clock.Advance(std::chrono::milliseconds{40});
    }

    [[nodiscard]] int Warnings(std::string_view text) const
    {
        int count = 0;
        for (std::size_t i = 0; i < m_sink.lines.size(); ++i)
        {
            if (m_sink.levels[i] == Core::LogLevel::Warning && m_sink.lines[i].find(text) != std::string::npos)
            {
                ++count;
            }
        }
        return count;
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

// ADR 0030: the 60 FPS row's request reaches the app after the frame, once, and 60 FPS warns that it is experimental.
TEST_F(GameClientTest, SwitchingToSmoothWarnsOnce)
{
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .pacing = Kernel::PacingMode::Original,
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; }},
                      std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    EXPECT_EQ(Warnings("60 FPS is experimental"), 0);
    EXPECT_FALSE(client.TakePacingRequest().has_value());

    client.Pacing().requested = Kernel::PacingMode::Smooth;
    EXPECT_EQ(client.TakePacingRequest(), Kernel::PacingMode::Smooth);
    EXPECT_EQ(client.Pacing().mode, Kernel::PacingMode::Smooth);
    EXPECT_FALSE(client.Pacing().requested.has_value());
    EXPECT_FALSE(client.TakePacingRequest().has_value());
    EXPECT_EQ(Warnings("60 FPS is experimental"), 1);

    client.Pacing().requested = Kernel::PacingMode::Original;
    EXPECT_EQ(client.TakePacingRequest(), Kernel::PacingMode::Original);
    EXPECT_EQ(Warnings("60 FPS is experimental"), 1);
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
    client.Pacing().time = Kernel::StepTime(Kernel::StepRate::Sixty);
    EXPECT_EQ(&client.World().Time(), &client.Pacing().time) << "the world lends the app's time base";
    std::vector<bool> references;
    for (int frame = 0; frame < 5; ++frame)
    {
        RunFrame(client);
        references.push_back(client.Pacing().time.ReferenceStep());
    }
    EXPECT_EQ(references, (std::vector<bool>{false, false, true, false, true}));
}

// ADR 0030: 60 FPS runs the logic at 60 steps a second, and the original pace at 25.
TEST_F(GameClientTest, SmoothRunsSixtyStepsPerSecond)
{
    for (const auto& [pace, rate] : {std::pair{Kernel::PacingMode::Smooth, Kernel::StepRate::Sixty},
                                     std::pair{Kernel::PacingMode::Original, Kernel::StepRate::Original}})
    {
        GameClient client(*m_data, m_devices,
                          GameClientOptions{.dataRoot = m_dataRoot,
                                            .version = "0.0.0",
                                            .pacing = pace,
                                            .crtSeed = 1,
                                            .loginSeed = [] { return std::uint32_t{1}; }},
                          std::nullopt);
        EXPECT_EQ(client.Pacing().time.StepsPerSecond(), rate);
    }
}

// A switch rebuilds the time base at the new pace's rate.
TEST_F(GameClientTest, ASwitchRestartsTheTimeBaseAtTheNewPacesRate)
{
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .pacing = Kernel::PacingMode::Original,
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; }},
                      std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    client.Pacing().time = Kernel::StepTime(Kernel::StepRate::Sixty);
    client.Pacing().requested = Kernel::PacingMode::Smooth;
    ASSERT_TRUE(client.TakePacingRequest().has_value());
    EXPECT_EQ(client.Pacing().time.StepsPerSecond(), Kernel::StepRateOf(Kernel::PacingMode::Smooth));
}

TEST_F(GameClientTest, StartingInSmoothWarnsAndARequestForTheSamePaceIsDropped)
{
    GameClient client(*m_data, m_devices,
                      GameClientOptions{.dataRoot = m_dataRoot,
                                        .version = "0.0.0",
                                        .pacing = Kernel::PacingMode::Smooth,
                                        .crtSeed = 1,
                                        .loginSeed = [] { return std::uint32_t{1}; }},
                      std::nullopt);
    ASSERT_TRUE(client.Start().HasValue());
    EXPECT_EQ(Warnings("60 FPS is experimental"), 1);
    client.Pacing().requested = Kernel::PacingMode::Smooth;
    EXPECT_FALSE(client.TakePacingRequest().has_value());
    EXPECT_FALSE(client.Pacing().requested.has_value());
    EXPECT_EQ(Warnings("60 FPS is experimental"), 1);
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
        loop.Render(0.0f);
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
            loop.Render(0.0f);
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

// 0x4b32be: a map the original does not survive sends WM_DESTROY in the middle of the frame (0x5f91bb, Q-C180), which
// blocks the music for good (0x4acfd3); the frame jumps over the ambience and the music (0x6381ac).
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
} // namespace
} // namespace Client::App
