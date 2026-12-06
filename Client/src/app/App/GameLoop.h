#pragma once

#include "Kernel/FaithfulPacer.h"
#include "App/FixedStep.h"
#include "App/FrameRateMeter.h"
#include "App/FrameStats.h"
#include "Scenes/ILoopClient.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/PacingMode.h"
#include "Platform/WindowState.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Input/InputState.h"

#include <optional>

// The game loop (CL3.2): per frame, the network (the CL4.1 Poll), the logic steps due and the drawing.
//
// In Decoupled, the frame is measured from one Now() to the next, at the start of RunFrame after the Poll, and goes to
// a FixedStep: the drawing is interpolated with its alpha. The first frame only sets the start, and a frame with a
// scene change sets it again after its steps: the time to enter a scene is not game time, as in the original, which
// does not measure the steps. With an FPS cap (maxFps, MuMain's FpsCap), after drawing it sleeps until the frame's
// target: 1 s / maxFps after the previous one's, or after where the previous one ended if it overran
// (SleepRestOfFrame). So what runs between two RunFrame does not add up, and the cap never gives fewer FPS than having
// none. In Faithful, it goes to a FaithfulPacer: the Poll, BeginFrame, those steps, StartMeasure, the drawing with
// alpha 0 and EndFrame; the Poll stays outside the measurement, and the cap is not used (Resolve does not allow it).
namespace Client::App
{
class GameLoop
{
public:
    // maxFps: the normal mode's FPS cap; 0 or less is no cap. Main passes 0 or a value from MinFpsLimit to MaxFpsLimit
    // (Resolve and EffectiveMaxFps). With `log`, a Debug line every FrameStatsInterval: the steps and draws per second
    // and the mean and worst draw time (ADR 0030).
    GameLoop(Core::IClock& clock, Scenes::ILoopClient& client, Kernel::PacingMode mode, int maxFps = 0,
             Core::Log* log = nullptr);
    // The pace, its FPS cap and its step rate from the next frame (ADR 0030). At StepRate::Sixty, Smooth draws once per
    // step: a frame without a due step does not draw and waits for the next.
    void SetMode(Kernel::PacingMode mode, int maxFps, Kernel::StepRate rate);
    // The display's refresh interval (Platform::Sdl::Window::RefreshInterval): at 60 steps per second, a frame within
    // DisplaySnap of it counts as exactly one. Empty, none.
    void SetDisplayInterval(std::optional<Core::Duration> interval);
    // One frame: a Poll, the steps due and the drawing if `state.minimized` is false and the client does not hold the
    // last frame (ILoopClient::HoldsTheLastFrame). The Poll always runs, also minimized and in a frame without steps.
    // Without drawing, Decoupled sleeps until the next step instead of spinning; in Faithful, the wait always runs.
    // Each step gets `input`, and after the first one GameLoop calls ConsumeEdges on it: a press is seen by a single
    // step, and in a frame without steps `input` is untouched and the press waits for the next (CL3.3, Q-C45). Returns
    // how many steps ran.
    int RunFrame(const Platform::WindowState& state, Input::InputState& input);
    [[nodiscard]] const FrameStats& Stats() const;
    [[nodiscard]] float LastAlpha() const;

private:
    int RunDecoupled(const Platform::WindowState& state, Input::InputState& input);
    int RunSixty(const Platform::WindowState& state, Input::InputState& input);
    // The frame since the last Now(), snapped to the display's interval.
    [[nodiscard]] Core::Duration MeasureTheFrame(Core::Duration now);
    int RunFaithful(const Platform::WindowState& state, Input::InputState& input);
    void RunSteps(int steps, Input::InputState& input);
    // The FPS cap, after drawing the frame that started at `frameStart`.
    void SleepRestOfFrame(Core::Duration frameStart);
    void Draw(float alpha);
    void LogTheFrameStats();

    Core::IClock& m_clock;
    Scenes::ILoopClient& m_client;
    Kernel::PacingMode m_mode;
    Kernel::StepRate m_rate;
    std::optional<Core::Duration> m_displayInterval;
    // 1 s / maxFps, or 0 without a cap.
    Core::Duration m_minFrameTime{};
    // Where the next frame's target counts from: how far the last one slept, or where it ended if it overran. Empty
    // before the first, when minimizing and if the clock went back during the frame.
    std::optional<Core::Duration> m_frameDeadline;
    FixedStep m_fixedStep;
    Kernel::FaithfulPacer m_pacer;
    // Empty before the first frame.
    std::optional<Core::Duration> m_lastNow;
    FrameStats m_stats;
    float m_lastAlpha = 0.0f;
    Core::Log* m_log = nullptr;
    // From the first frame, with `m_log`.
    std::optional<FrameRateMeter> m_statsLine;
    // The worst draw since the last line.
    Core::Duration m_worstDraw{};
};
} // namespace Client::App
