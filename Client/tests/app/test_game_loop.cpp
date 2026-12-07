#include "App/GameLoop.h"

#include "Kernel/PacingMode.h"
#include "Platform/WindowState.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Scenes/IScene.h"
#include "Render/Frame/SceneCanvas.h"
#include "Kernel/SceneId.h"
#include "Scenes/SceneManager.h"
#include "support/FakeClock.h"
#include "support/FakeSceneFrameHooks.h"
#include "support/RecordingClient.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Client::App::GameLoop in Smooth (60 FPS): the fixed step of 60 a second with the fake clock, one draw per step. And
// the network Poll in both paces (CL4.1).
namespace
{
using namespace std::chrono_literals;
using Client::App::GameLoop;
using Client::Core::Duration;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Kernel::PacingMode;
using Client::Platform::WindowState;
using Client::Tests::FakeClock;
using Client::Tests::LoopCall;
using Client::Tests::RecordingClient;

// 1/60 s, rounded up to the nanosecond: the time of one step in Smooth.
constexpr Duration OneStep = 16'666'667ns;

struct AbortedSceneCalls
{
    int steps = 0;
    int renders = 0;
    int leaves = 0;
    bool holdFrame = false;
};

class AbortedFrameScene final : public Client::Scenes::IScene
{
public:
    AbortedFrameScene(AbortedSceneCalls& calls, FakeClock& clock, Duration renderCost)
        : m_calls(calls), m_clock(clock), m_renderCost(renderCost)
    {
    }
    Client::Core::Expected<void, std::string> Enter() override
    {
        return {};
    }
    void Step(const InputState&) override
    {
        ++m_calls.steps;
    }
    void Render(Client::Render::Frame::SceneCanvas&) override
    {
        ++m_calls.renders;
        m_clock.Advance(m_renderCost);
    }
    void Leave() override
    {
        ++m_calls.leaves;
    }
    std::optional<Client::Kernel::SceneId> Next() const override
    {
        return std::nullopt;
    }
    bool WantsToQuit() const override
    {
        return false;
    }
    bool WantsTextInput() const override
    {
        return false;
    }
    bool HoldsTheLastFrame() const override
    {
        return m_calls.holdFrame;
    }

private:
    AbortedSceneCalls& m_calls;
    FakeClock& m_clock;
    Duration m_renderCost;
};

// NoStepOnAbort is observed through the real manager, in both modes and with several steps pending.
TEST(GameLoopTest, ASessionApplicationFailureStopsTheSceneInTheSameFrame)
{
    for (const PacingMode mode : {PacingMode::Smooth, PacingMode::Original})
    {
        for (const auto elapsed : {0ms, 16ms, 120ms})
        {
            AbortedSceneCalls calls;
            Client::Tests::RecordingFrameTarget target;
            Client::Tests::RecordingSink sink;
            Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
            FakeClock clock;
            int polls = 0;
            {
                Client::Tests::FakeSceneFrameHooks hooks(
                    [&polls]() -> Client::Core::Expected<void, std::string>
                    {
                        ++polls;
                        if (polls == 1)
                        {
                            return {};
                        }
                        return Client::Core::Unexpected(std::string("falló la recepción"));
                    });
                Client::Scenes::SceneManager manager(
                    [&calls, &clock, elapsed](Client::Kernel::SceneId)
                    { return std::make_unique<AbortedFrameScene>(calls, clock, elapsed); }, target, clock, hooks, log);
                ASSERT_TRUE(manager.Start(Client::Kernel::SceneId::Loading).HasValue());
                GameLoop loop(clock, manager, mode);
                InputState input;
                loop.RunFrame(WindowState{}, input);
                // Smooth's first frame runs no step and does not draw: the time passes outside.
                if (mode == PacingMode::Smooth)
                    clock.Advance(elapsed);
                calls = {};
                calls.holdFrame = true;
                target.frames.clear();
                const int attemptedSteps = loop.RunFrame(WindowState{}, input);
                if (elapsed == 120ms)
                {
                    EXPECT_GE(attemptedSteps, 2);
                }
                manager.Request(Client::Kernel::SceneId::Login);
                EXPECT_TRUE(manager.Failure().has_value());
                EXPECT_EQ(calls.steps, 0);
                EXPECT_EQ(calls.renders, 0);
                EXPECT_EQ(calls.leaves, 0);
                EXPECT_TRUE(target.frames.empty());
                loop.RunFrame(WindowState{}, input);
                EXPECT_EQ(polls, 2);
            }
            EXPECT_EQ(calls.leaves, 1);
        }
    }
}

// How far frame `frame` advances so that `framesPerSecond` frames add up to exactly 1 s.
Duration FrameTime(std::int64_t frame, std::int64_t framesPerSecond)
{
    const std::int64_t second = Duration{1s}.count();
    return Duration{(frame + 1) * second / framesPerSecond - frame * second / framesPerSecond};
}

class GameLoopTest : public ::testing::TestWithParam<int>
{
};

// In 4 simulated s, 240 steps at any frame rate that runs a step in each frame, and one draw per frame. The first frame
// only sets the start and waits for the first step, which the second runs. Also the frame that runs the most steps: 3
// at 25 FPS, 60 at 1 FPS (like largestStep in MuMain's test_reference_frame_steps.cpp). Without it, a loop that ran 2
// steps every two frames would give the same total.
TEST_P(GameLoopTest, SixtyStepsPerSecondAtAnyFrameRate)
{
    const std::int64_t framesPerSecond = GetParam();
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 1);
    const Duration start = clock.Now();

    const std::int64_t frames = 4 * framesPerSecond;
    int largestStep = 0;
    for (std::int64_t frame = 0; frame < frames; ++frame)
    {
        clock.Advance(FrameTime(frame, framesPerSecond));
        largestStep = std::max(largestStep, loop.RunFrame(WindowState{}, input));
    }

    EXPECT_EQ(clock.Now() - start, 4s);
    EXPECT_EQ(client.steps, 241u);
    EXPECT_EQ(loop.Stats().steps, 241u);
    EXPECT_EQ(loop.Stats().frames, static_cast<std::uint64_t>(frames + 2));
    EXPECT_EQ(client.draws, static_cast<std::uint64_t>(frames + 1));
    EXPECT_EQ(loop.Stats().clampedFrames, 0u);
    EXPECT_EQ(largestStep, (60 + framesPerSecond - 1) / framesPerSecond);
}

// Frame times that are whole nanoseconds: at 30 FPS the rounding of 1/30 s alternates 1 and 3 steps.
INSTANTIATE_TEST_SUITE_P(FrameRates, GameLoopTest, ::testing::Values(1, 20, 25, 50));

// A 51 ms frame runs 3 steps and draws once, with the time of a step's fraction left for the next.
TEST(GameLoopTest, ASlowFrameCatchesUpWithThreeSteps)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
    client.renderCost = 51ms;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 1);
    client.renderCost = 0ms;

    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 3);
    EXPECT_EQ(client.draws, 2u);
    EXPECT_GT(loop.Stats().accumulated, 0ns);
    EXPECT_LT(loop.Stats().accumulated, OneStep);
}

// Entering a scene runs inside a step (0x6349a0 from 0x634c8e, the load outside the loop), and the original
// measures from after the steps (0x63852b): the time to load a scene is not game time. A step that changes scene and
// takes 2 s leaves the next frame at 1 step; the same step without the scene change does count, and the next frame
// catches up to the cap.
TEST(GameLoopTest, TheTimeOfASceneChangeDoesNotCount)
{
    for (const bool changesTheScene : {true, false})
    {
        SCOPED_TRACE(changesTheScene);
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, PacingMode::Smooth};
        InputState input;
        ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
        client.stepCost = 2s;
        client.changesTheSceneInAStep = changesTheScene;
        ASSERT_EQ(loop.RunFrame(WindowState{}, input), 1);
        client.stepCost = 0ms;
        client.changesTheSceneInAStep = false;

        clock.Advance(17ms);
        EXPECT_EQ(loop.RunFrame(WindowState{}, input), changesTheScene ? 1 : 60);
    }
}

TEST(GameLoopTest, AClockThatGoesBackRunsNoSteps)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    // Far from 0: Now() does not go below 0 (IClock). The first frame sleeps a step.
    clock.Advance(100ms);
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);

    clock.Advance(-50ms);
    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 0);
    EXPECT_EQ(loop.Stats().accumulated, 0ns);

    // The next one is measured from the new value: it runs the step the frame waited for.
    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 1);
}

// With VSync off, two frames can read the same instant: the second runs no step and does not draw.
TEST(GameLoopTest, AClockThatDoesNotMoveRunsNoSteps)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 1);

    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 0);

    EXPECT_EQ(client.steps, 1u);
    EXPECT_EQ(client.draws, 1u);
}

// Each frame sleeps what is left until the next step, so the loop sleeps instead of spinning.
TEST(GameLoopTest, AMinimizedWindowStepsWithoutDrawing)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    WindowState minimized;
    minimized.minimized = true;

    for (int frame = 0; frame < 61; ++frame)
    {
        loop.RunFrame(minimized, input);
    }

    EXPECT_EQ(client.steps, 60u);
    EXPECT_EQ(client.draws, 0u);
    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 61u);
    EXPECT_TRUE(std::ranges::all_of(sleeps, [](Duration sleep) { return sleep > 16ms && sleep <= OneStep; }));
}

// With the frame held (the login's connect, which in the original blocks before the drawing, Q-C85), like
// minimized: the network and the steps go on, it does not draw and sleeps until the next step. When released, it
// draws again.
TEST(GameLoopTest, AHeldFrameStepsWithoutDrawing)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    client.holdsTheLastFrame = true;

    for (int frame = 0; frame < 61; ++frame)
    {
        loop.RunFrame(WindowState{}, input);
    }

    EXPECT_EQ(client.polls, 61u);
    EXPECT_EQ(client.steps, 60u);
    EXPECT_EQ(client.draws, 0u);
    EXPECT_EQ(clock.Sleeps().size(), 61u);

    client.holdsTheLastFrame = false;
    loop.RunFrame(WindowState{}, input);
    EXPECT_EQ(client.draws, 1u);
}

// The held frame is checked after the steps: the step that starts the connect (the one that enters the login) no
// longer lets its frame draw. Checked before, that frame would be the login without the notice.
TEST(GameLoopTest, AHoldFromAStepSkipsThatFramesDrawing)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    loop.RunFrame(WindowState{}, input);
    clock.Advance(OneStep);
    loop.RunFrame(WindowState{}, input);
    client.calls.clear();
    client.holdsAfterAStep = true;

    clock.Advance(OneStep);
    loop.RunFrame(WindowState{}, input);

    EXPECT_EQ(client.calls, (std::vector<LoopCall>{LoopCall::Poll, LoopCall::Step}));
}

// 10 ms accumulated leave 1/60 s − 10 ms of sleep, not a whole step.
TEST(GameLoopTest, AMinimizedWindowSleepsWhatIsLeftOfTheStep)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 1);
    clock.Advance(10ms);
    WindowState minimized;
    minimized.minimized = true;
    const std::size_t sleeps = clock.Sleeps().size();

    EXPECT_EQ(loop.RunFrame(minimized, input), 0);
    ASSERT_EQ(clock.Sleeps().size(), sleeps + 1);
    EXPECT_EQ(clock.Sleeps().back(), OneStep - 10ms);
    EXPECT_EQ(loop.RunFrame(minimized, input), 1);
}

// With SdlClock, the first Now() comes after creating the window, and the time that took is not steps.
TEST(GameLoopTest, TheFirstFrameOnlySetsTheStart)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    clock.Advance(5s);

    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 0);
    EXPECT_EQ(loop.Stats().clampedFrames, 0u);
    EXPECT_EQ(client.steps, 0u);
    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 1);
}

// A frame of 2 steps with a press: the first sees it, and the second does not (Q-C45). The key stays down:
// ConsumeEdges clears the edges and not the state.
TEST(GameLoopTest, APressIsSeenByExactlyOneStep)
{
    FakeClock clock;
    RecordingClient client{clock};
    client.watchedKey = Key::A;
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);

    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::A});
    clock.Advance(17ms);

    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 2);
    EXPECT_EQ(client.sawPress, (std::vector<bool>{true, false}));
    EXPECT_TRUE(input.IsDown(Key::A));
    EXPECT_FALSE(input.WasPressed(Key::A));
}

// A press and its release in a frame without steps: the frame does not touch the input, and the first step that
// comes sees the press, even if the key is already up. The step after it does not.
TEST(GameLoopTest, APressInAFrameWithoutStepsWaitsForTheNextStep)
{
    FakeClock clock;
    RecordingClient client{clock};
    client.watchedKey = Key::Space;
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 1);
    client.sawPress.clear();

    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::Space});
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyUp, .key = Key::Space});
    clock.Advance(4ms);
    ASSERT_EQ(loop.RunFrame(WindowState{}, input), 0);
    EXPECT_TRUE(input.WasPressed(Key::Space));

    for (int frame = 0; client.steps < 3 && frame < 60; ++frame)
    {
        clock.Advance(4ms);
        loop.RunFrame(WindowState{}, input);
    }

    EXPECT_EQ(client.sawPress, (std::vector<bool>{true, false}));
    EXPECT_FALSE(input.IsDown(Key::Space));
}

// The FPS cap (MaxFps, MuMain's FpsCap) at 60 steps a second: with 25, a frame that draws in 3 ms sleeps the 37 it
// lacks to reach its target, 40 ms after the previous one. The first frame only waits for the first step. The cap
// lowers the draws and not the steps: 25 draws in 976.67 ms of frames run their 58 steps.
TEST(GameLoopTest, AnFpsCapSleepsWhatIsLeftOfTheFrame)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 25};
    InputState input;
    client.renderCost = 3ms;

    for (int frame = 0; frame <= 25; ++frame)
    {
        loop.RunFrame(WindowState{}, input);
    }

    EXPECT_EQ(client.steps, 58u);
    EXPECT_EQ(client.draws, 25u);
    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 26u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_TRUE(std::all_of(sleeps.begin() + 1, sleeps.end(), [](Duration sleep) { return sleep == 37ms; }));
    EXPECT_EQ(clock.Now(), OneStep + 1s);
}

// With 50 (20 ms) and 5 ms steps, the frame that runs a step sleeps 15 ms.
TEST(GameLoopTest, TheFpsCapCountsTheStepsToo)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 50};
    InputState input;
    client.stepCost = 5ms;

    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 0);
    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 1);

    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 2u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 15ms);
}

// A frame that already took longer than the cap does not sleep, and neither does one without a cap (0, the
// default). Only the first, which runs no step, waits for one.
TEST(GameLoopTest, AFrameLongerThanTheFpsCapDoesNotSleep)
{
    for (const int maxFps : {100, 0})
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, PacingMode::Smooth, maxFps};
        InputState input;
        client.renderCost = 20ms;

        for (int frame = 0; frame < 10; ++frame)
        {
            loop.RunFrame(WindowState{}, input);
        }

        EXPECT_EQ(client.draws, 9u) << "maxFps " << maxFps;
        EXPECT_EQ(clock.Sleeps().size(), 1u) << "maxFps " << maxFps;
    }
}

// Minimized, the cap is not used: it sleeps what is left until the next step, as without a cap. And on return, the
// target starts over from the frame's Now(). With 40 (25 ms): the visible frame sleeps 25 until 41.67 ms; the
// minimized one 8.33, until the step at 50 ms; and the visible one after it 25, until 75 and not until the old
// target's 66.67.
TEST(GameLoopTest, AMinimizedWindowIgnoresTheFpsCap)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 40};
    InputState input;
    WindowState minimized;
    minimized.minimized = true;

    loop.RunFrame(WindowState{}, input);
    loop.RunFrame(WindowState{}, input);
    loop.RunFrame(minimized, input);
    loop.RunFrame(WindowState{}, input);

    EXPECT_EQ(client.steps, 3u);
    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 4u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 25ms);
    EXPECT_EQ(sleeps[2], 8'333'333ns);
    EXPECT_EQ(sleeps[3], 25ms);
}

// If the clock goes back during the frame (only the FakeClock, without going below 0), the cap does not sleep: the
// subtraction would give more than a whole frame.
TEST(GameLoopTest, AClockThatGoesBackDuringTheFrameDoesNotSleep)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 100};
    InputState input;
    clock.Advance(100ms);
    client.renderCost = -5ms;

    loop.RunFrame(WindowState{}, input);
    loop.RunFrame(WindowState{}, input);

    EXPECT_EQ(client.draws, 1u);
    EXPECT_EQ(clock.Sleeps().size(), 1u);
}

// What runs between two RunFrame (the events, --stats) does not add up: each frame's target is the previous one's
// plus 40 ms. With 1 ms outside and 2 of drawing, the first drawn frame sleeps 38 and the others 37, and 99 frames
// after it are still 99 × 40 ms.
TEST(GameLoopTest, TheFpsCapDoesNotAddTheTimeBetweenFrames)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 25};
    InputState input;
    client.renderCost = 2ms;

    for (int frame = 0; frame < 100; ++frame)
    {
        loop.RunFrame(WindowState{}, input);
        clock.Advance(1ms);
    }

    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 100u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 38ms);
    EXPECT_TRUE(std::all_of(sleeps.begin() + 2, sleeps.end(), [](Duration sleep) { return sleep == 37ms; }));
    EXPECT_EQ(clock.Now(), OneStep + 2ms + 3960ms);
}

// If a frame overruns the target, the next counts from where it ended, not from the following frame's Now(): what
// runs between the two does not add up either. With 50 (20 ms), 12 ms of drawing and 10 outside, each frame lasts 22:
// only the first drawn one sleeps (8 ms). Counting from the Now(), one in two would sleep and the cap would give fewer
// FPS than no cap.
TEST(GameLoopTest, AfterAMissedDeadlineTheTimeBetweenFramesStillCounts)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 50};
    InputState input;
    client.renderCost = 12ms;

    for (int frame = 0; frame < 6; ++frame)
    {
        loop.RunFrame(WindowState{}, input);
        clock.Advance(10ms);
    }

    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 2u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 8ms);
    EXPECT_EQ(clock.Now(), OneStep + 128ms);
}

// A gap between frames longer than the cap counts too: the next frame is already late for its target and does not
// sleep, and the one after goes back to the cap. With 50, 10 ms of drawing and 25 ms outside after the first drawn.
TEST(GameLoopTest, ATimeBetweenFramesLongerThanTheFpsCapCountsToo)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 50};
    InputState input;
    client.renderCost = 10ms;

    loop.RunFrame(WindowState{}, input);
    // Draws until 26.67 ms and sleeps until the target, at 36.67.
    loop.RunFrame(WindowState{}, input);
    clock.Advance(25ms);
    // The target was at 56.67, and the frame starts at 61.67: it draws until 71.67 without sleeping.
    loop.RunFrame(WindowState{}, input);
    // The target, 20 ms after 71.67: it draws until 81.67 and sleeps 10.
    loop.RunFrame(WindowState{}, input);

    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 3u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 10ms);
    EXPECT_EQ(sleeps[2], 10ms);
    EXPECT_EQ(clock.Now(), OneStep + 75ms);
}

// If the clock goes back between two frames (only the FakeClock), the previous target is left ahead and is of no
// use: the frame counts from its Now(). With 40 and 2 ms of drawing, after going back 5 ms it sleeps 23, not the 28
// left for the old target plus 25.
TEST(GameLoopTest, AClockThatGoesBackBetweenFramesStartsTheFpsCapOver)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 40};
    InputState input;
    client.renderCost = 2ms;

    loop.RunFrame(WindowState{}, input);
    loop.RunFrame(WindowState{}, input);
    clock.Advance(-5ms);
    loop.RunFrame(WindowState{}, input);

    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 3u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 23ms);
    EXPECT_EQ(sleeps[2], 23ms);
}

// After a frame longer than the cap, the next counts from where the long one ended: it sleeps the whole 17 ms and does
// not catch up with a shorter frame.
TEST(GameLoopTest, AfterALongFrameTheFpsCapStartsOver)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth, 50};
    InputState input;

    client.renderCost = 3ms;
    loop.RunFrame(WindowState{}, input);
    loop.RunFrame(WindowState{}, input);
    client.renderCost = 25ms;
    loop.RunFrame(WindowState{}, input);
    client.renderCost = 3ms;
    loop.RunFrame(WindowState{}, input);

    const auto sleeps = clock.Sleeps();
    ASSERT_EQ(sleeps.size(), 3u);
    EXPECT_EQ(sleeps[0], OneStep);
    EXPECT_EQ(sleeps[1], 17ms);
    EXPECT_EQ(sleeps[2], 17ms);
}

// In Faithful the cap is not used (Resolve does not allow it either): it waits like the original. With 1, which
// outside Faithful would sleep almost 1 s per frame, the sleeps are the same as without a cap.
TEST(GameLoopTest, AFaithfulLoopIgnoresTheFpsCap)
{
    std::vector<std::vector<Duration>> sleeps;
    for (const int maxFps : {0, 1})
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, PacingMode::Original, maxFps};
        InputState input;
        client.renderCost = 3ms;
        for (int frame = 0; frame < 10; ++frame)
        {
            loop.RunFrame(WindowState{}, input);
        }
        sleeps.emplace_back(clock.Sleeps().begin(), clock.Sleeps().end());
    }

    EXPECT_FALSE(sleeps[0].empty());
    EXPECT_EQ(sleeps[0], sleeps[1]);
}
// The order of a frame (CL4.1): the network once, before the steps, and the drawing at the end. The second frame
// runs two steps: in Smooth, 17 ms after the first's wait for a step; in Faithful, with a first drawing
// of 100 ms, which measures 6 ticks (93 ms) and leaves the accumulator at 93 after the initial value's step. A Poll
// after the steps or one per step would give another order; in faithful mode, FaithfulDoesNotMeasureThePoll does not
// tell them apart, and this one does.
TEST(GameLoopTest, PollsOncePerFrameBeforeTheSteps)
{
    struct Case
    {
        PacingMode mode;
        const char* name;
        Duration firstRender;
        Duration betweenFrames;
    };
    for (const Case& mode :
         {Case{PacingMode::Smooth, "Smooth", 0ms, 17ms}, Case{PacingMode::Original, "Faithful", 100ms, 0ms}})
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, mode.mode};
        InputState input;
        client.renderCost = mode.firstRender;
        loop.RunFrame(WindowState{}, input);
        EXPECT_EQ(client.polls, 1u) << mode.name;
        ASSERT_FALSE(client.calls.empty()) << mode.name;
        EXPECT_EQ(client.calls.front(), LoopCall::Poll) << mode.name;

        client.renderCost = 0ms;
        client.calls.clear();
        clock.Advance(mode.betweenFrames);

        EXPECT_EQ(loop.RunFrame(WindowState{}, input), 2) << mode.name;
        EXPECT_EQ(client.calls,
                  (std::vector<LoopCall>{LoopCall::Poll, LoopCall::Step, LoopCall::Step, LoopCall::Render}))
            << mode.name;
    }
}

// P-C61: each loop with the window not minimized ends with FinishTheLoop, after the drawing and also with the frame
// held, where the original runs the frame without presenting it; minimized, it does not (WinMain's frameless
// branch). In both modes; in Smooth, a frame with a step, since one without steps does not draw.
TEST(GameLoopTest, EachLoopNotMinimizedFinishesAfterTheDrawing)
{
    WindowState minimized;
    minimized.minimized = true;
    for (const PacingMode mode : {PacingMode::Smooth, PacingMode::Original})
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, mode};
        InputState input;
        if (mode == PacingMode::Smooth)
        {
            loop.RunFrame(WindowState{}, input);
            clock.Advance(OneStep);
        }

        loop.RunFrame(WindowState{}, input);
        ASSERT_EQ(client.finishedLoops.size(), 1u);
        EXPECT_EQ(client.finishedLoops[0], client.calls.size());
        EXPECT_EQ(client.calls.back(), LoopCall::Render);

        client.holdsTheLastFrame = true;
        clock.Advance(OneStep);
        loop.RunFrame(WindowState{}, input);
        EXPECT_EQ(client.finishedLoops.size(), 2u);
        EXPECT_EQ(client.draws, 1u) << "retenido no dibuja";

        client.holdsTheLastFrame = false;
        clock.Advance(OneStep);
        loop.RunFrame(minimized, input);
        EXPECT_EQ(client.finishedLoops.size(), 2u);
    }
}

// Minimized there is no drawing, but the network goes on, as in the original (0x4e1d50 runs on every loop of
// WinMain): 61 frames are 61 polls, with the 60 steps of AMinimizedWindowStepsWithoutDrawing. In faithful mode, also
// one per frame.
TEST(GameLoopTest, PollsWhileMinimized)
{
    WindowState minimized;
    minimized.minimized = true;
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, PacingMode::Smooth};
        InputState input;
        for (int frame = 0; frame < 61; ++frame)
        {
            loop.RunFrame(minimized, input);
        }

        EXPECT_EQ(client.polls, 61u);
        EXPECT_EQ(client.steps, 60u);
        EXPECT_EQ(client.draws, 0u);
    }
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, PacingMode::Original};
        InputState input;
        for (int frame = 0; frame < 26; ++frame)
        {
            loop.RunFrame(minimized, input);
        }

        EXPECT_EQ(client.polls, 26u);
        EXPECT_EQ(client.draws, 0u);
    }
}

// In faithful mode the Poll goes before BeginFrame, outside the measurement, like the original's message loop: its
// time is lost in whole ticks, like the steps' time (Q-C44). With 20 ms polls, which always cross a tick edge, each
// frame lasts 4 ticks and not 3: in 3 s, 48 frames and 56 steps. If the poll were inside the measurement, the 40 ms
// wait would hide it and they would be 64 and 74, as without a poll. With 10 ms polls, which cross none, nothing is
// lost: 64 and 74.
TEST(GameLoopTest, FaithfulDoesNotMeasureThePoll)
{
    struct Case
    {
        Duration pollCost;
        std::uint64_t frames;
        std::uint64_t steps;
    };
    for (const Case& expected : {Case{20ms, 48, 56}, Case{10ms, 64, 74}})
    {
        FakeClock clock;
        RecordingClient client{clock};
        GameLoop loop{clock, client, PacingMode::Original};
        InputState input;
        client.pollCost = expected.pollCost;

        std::uint64_t frames = 0;
        while (clock.Now() < 3s)
        {
            loop.RunFrame(WindowState{}, input);
            ++frames;
        }

        const auto pollMs = std::chrono::duration_cast<std::chrono::milliseconds>(expected.pollCost).count();
        EXPECT_EQ(frames, expected.frames) << "polls de " << pollMs << " ms";
        EXPECT_EQ(client.steps, expected.steps) << "polls de " << pollMs << " ms";
        EXPECT_EQ(client.polls, frames) << "polls de " << pollMs << " ms";
        EXPECT_EQ(clock.Now(), 3s) << "polls de " << pollMs << " ms";
    }
}
// ADR 0030: switching the pace restarts the loop's measure. Ten seconds in one pace do not run as steps in the other.
TEST(GameLoopTest, SwitchingThePaceRunsNoBurst)
{
    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
    for (int frame = 0; frame < 625; ++frame)
    {
        loop.RunFrame(WindowState{}, input);
        clock.Advance(16ms);
    }
    loop.SetMode(PacingMode::Original, 0);
    EXPECT_LE(loop.RunFrame(WindowState{}, input), 1);
    for (int frame = 0; frame < 200; ++frame)
    {
        loop.RunFrame(WindowState{}, input);
    }
    loop.SetMode(PacingMode::Smooth, 0);
    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 0);
    EXPECT_EQ(loop.RunFrame(WindowState{}, input), 1);
}

// ADR 0030: one Debug line every 10 s with the steps and draws per second and the draw time, in both paces.
TEST(GameLoopTest, TheFrameStatsLineCountsTheDraws)
{
    for (const PacingMode mode : {PacingMode::Smooth, PacingMode::Original})
    {
        FakeClock clock;
        RecordingClient client{clock};
        Client::Tests::RecordingSink sink;
        Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
        GameLoop loop{clock, client, mode, 0, &log};
        InputState input;
        const auto statsLines = [&sink]
        {
            return std::count_if(sink.lines.begin(), sink.lines.end(),
                                 [](const std::string& line) { return line.find("frame stats") != std::string::npos; });
        };
        client.renderCost = 4ms;
        std::uint64_t frames = 0;
        while (clock.Now() < 9s)
        {
            client.renderCost = frames == 7 ? 9ms : 4ms;
            loop.RunFrame(WindowState{}, input);
            ++frames;
            if (mode == PacingMode::Smooth)
            {
                clock.Advance(16ms);
            }
        }
        EXPECT_EQ(statsLines(), 0);
        // Smooth's first frame runs no step and does not draw.
        EXPECT_EQ(loop.Stats().draws, mode == PacingMode::Smooth ? frames - 1 : frames);
        while (statsLines() == 0 && clock.Now() < 12s)
        {
            loop.RunFrame(WindowState{}, input);
            if (mode == PacingMode::Smooth)
            {
                clock.Advance(16ms);
            }
        }
        ASSERT_EQ(statsLines(), 1);
        const std::string& line = sink.lines.back();
        EXPECT_NE(line.find("steps/s"), std::string::npos) << line;
        EXPECT_NE(line.find("draws/s"), std::string::npos) << line;
        EXPECT_NE(line.find("9.00 ms worst"), std::string::npos) << line;
        EXPECT_EQ(sink.levels.back(), Client::Core::LogLevel::Debug);
    }
}
// ADR 0030, Decision 3: at 60 steps per second, one draw per step. A loop at 60 Hz whose first frame waits for the
// first step; `render` is what each draw and its swap take, which paces the loop as VSync does.
class SixtyHertzLoop
{
public:
    explicit SixtyHertzLoop(std::optional<Duration> display)
    {
        loop.SetDisplayInterval(display);
        EXPECT_EQ(loop.RunFrame(WindowState{}, input), 0);
        EXPECT_EQ(client.draws, 0u);
    }

    // One frame whose draw takes `render`: its steps, and whether it drew.
    std::pair<int, bool> Frame(Duration render)
    {
        client.renderCost = render;
        const std::uint64_t draws = client.draws;
        const int steps = loop.RunFrame(WindowState{}, input);
        return {steps, client.draws == draws + 1};
    }

    FakeClock clock;
    RecordingClient client{clock};
    GameLoop loop{clock, client, PacingMode::Smooth};
    InputState input;
};

constexpr Duration SixtyHertz = OneStep;

TEST(GameLoopTest, ASixtyHertzDisplayRunsOneStepPerDraw)
{
    SixtyHertzLoop tested(SixtyHertz);
    const std::array<Duration, 5> jitter{-400us, 400us, -250us, 250us, 0us};
    for (std::size_t frame = 0; frame < 6'000; ++frame)
    {
        const auto [steps, drew] = tested.Frame(SixtyHertz + jitter[frame % jitter.size()]);
        ASSERT_EQ(steps, 1) << "frame " << frame;
        ASSERT_TRUE(drew) << "frame " << frame;
    }
}

TEST(GameLoopTest, ASlowerDisplayRunsTwoStepsSometimes)
{
    // 59.94 Hz: 1001 / 60000 s.
    constexpr Duration Ntsc = 16'683'333ns;
    SixtyHertzLoop tested(Ntsc);
    std::uint64_t frames = 0;
    while (tested.clock.Now() < 600s)
    {
        const auto [steps, drew] = tested.Frame(Ntsc);
        ASSERT_GE(steps, 1) << "frame " << frames;
        ASSERT_TRUE(drew) << "frame " << frames;
        ++frames;
    }
    // No drift: the steps are the time drawn so far, at 60 per second.
    const std::int64_t expected = (tested.clock.Now() - Ntsc).count() * 60 / Duration{1s}.count();
    EXPECT_NEAR(static_cast<double>(tested.client.steps), static_cast<double>(expected), 1.0);
    EXPECT_GT(tested.client.steps, frames);
}

TEST(GameLoopTest, NoStepNoDraw)
{
    SixtyHertzLoop tested(std::nullopt);
    ASSERT_EQ(tested.Frame(0ms), (std::pair<int, bool>{1, true}));
    tested.clock.Advance(5ms);
    const std::size_t sleeps = tested.clock.Sleeps().size();
    EXPECT_EQ(tested.Frame(0ms), (std::pair<int, bool>{0, false}));
    // It waits for the next step: 1/60 s after the last one, rounded up to the nanosecond.
    ASSERT_EQ(tested.clock.Sleeps().size(), sleeps + 1);
    EXPECT_EQ(tested.clock.Sleeps().back(), 11'666'667ns);
    EXPECT_EQ(tested.Frame(0ms), (std::pair<int, bool>{1, true}));
}

TEST(GameLoopTest, AHitchRunsAtMostOneSecond)
{
    SixtyHertzLoop tested(SixtyHertz);
    ASSERT_EQ(tested.Frame(3s).first, 1);
    EXPECT_EQ(tested.Frame(0ms), (std::pair<int, bool>{60, true}));
    EXPECT_EQ(tested.loop.Stats().clampedFrames, 1u);
}
} // namespace
