#include "App/GameLoop.h"

#include "App/FrameRateMeter.h"
#include "App/FrameStats.h"
#include "Core/Log.h"
#include "Diagnostics/Profiler.h"
#include "Scenes/ILoopClient.h"
#include "Kernel/LoopTiming.h"
#include "Platform/WindowState.h"
#include "Core/IClock.h"
#include "Input/InputState.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <ratio>

namespace Client::App
{
namespace
{
Core::Duration MinFrameTimeOf(int maxFps)
{
    return maxFps > 0 ? Core::Duration{std::chrono::seconds{1}} / maxFps : Core::Duration::zero();
}

double Milliseconds(Core::Duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}
} // namespace

GameLoop::GameLoop(Core::IClock& clock, Scenes::ILoopClient& client, int maxFps, Core::Log* log)
    : m_clock(clock), m_client(client), m_minFrameTime(MinFrameTimeOf(maxFps)), m_fixedStep(Kernel::StepRate::Sixty),
      m_log(log)
{
}

int GameLoop::RunFrame(const Platform::WindowState& state, Input::InputState& input)
{
    // The network first, also minimized: what arrives is seen by this frame's steps. The original dispatches the queue
    // after the frame (0x4be5b3), which between frames is the same. Its time goes into the frame (measured from one
    // Now() to the next, after the Poll). Minimized, the original spins nonstop and here the Poll runs at about 60 Hz
    // (it sleeps until the next step), plenty for a 20 s keepalive.
    if (m_log != nullptr && !m_statsLine)
    {
        m_statsLine.emplace(m_clock.Now(), FrameStatsInterval);
    }
    m_client.Poll();
    const int steps = StepAndDraw(state, input);
    ++m_stats.frames;
    m_stats.steps += static_cast<std::uint64_t>(steps);
    if (m_statsLine)
    {
        LogTheFrameStats();
    }
    return steps;
}

const FrameStats& GameLoop::Stats() const
{
    return m_stats;
}

void GameLoop::SetDisplayInterval(std::optional<Core::Duration> interval)
{
    m_displayInterval = interval;
}

void GameLoop::SetMaxFps(int maxFps)
{
    m_minFrameTime = MinFrameTimeOf(maxFps);
    m_frameDeadline.reset();
}

Core::Duration GameLoop::MeasureTheFrame(Core::Duration now)
{
    const Core::Duration frameTime = m_lastNow ? now - *m_lastNow : Core::Duration::zero();
    m_lastNow = now;
    if (m_displayInterval && frameTime >= *m_displayInterval - Kernel::DisplaySnap &&
        frameTime <= *m_displayInterval + Kernel::DisplaySnap)
    {
        return *m_displayInterval;
    }
    return frameTime;
}

int GameLoop::StepAndDraw(const Platform::WindowState& state, Input::InputState& input)
{
    const Core::Duration now = m_clock.Now();
    const int steps = m_fixedStep.Advance(MeasureTheFrame(now));
    if (m_fixedStep.LastFrameWasClamped())
    {
        ++m_stats.clampedFrames;
    }
    RunSteps(steps, input);
    if (m_client.TakeTheSceneChange())
    {
        m_lastNow = m_clock.Now();
    }
    m_stats.accumulated = m_fixedStep.Accumulated();
    // One draw per step: nothing is drawn between two steps.
    if (steps == 0 || state.minimized || m_client.HoldsTheLastFrame())
    {
        m_clock.SleepFor(m_fixedStep.UntilTheNextStep());
        m_frameDeadline.reset();
        if (steps > 0 && !state.minimized)
        {
            m_client.FinishTheLoop();
        }
        return steps;
    }
    Draw();
    m_client.FinishTheLoop();
    if (m_minFrameTime > Core::Duration::zero())
    {
        SleepRestOfFrame(now);
    }
    return steps;
}

void GameLoop::SleepRestOfFrame(Core::Duration frameStart)
{
    // The target is m_frameDeadline (how far the previous frame slept, or where it ended if it overran) plus
    // m_minFrameTime, not frameStart + m_minFrameTime: so what runs between two RunFrame (the events, --stats) falls
    // inside the frame and does not add up, and the rate stays at maxFps, or at what the machine gives if less. With no
    // previous target (the first frame, back from minimized) or one left ahead (the clock went back between frames), it
    // counts from frameStart.
    const bool followsLastDeadline = m_frameDeadline && frameStart >= *m_frameDeadline;
    const Core::Duration deadline = (followsLastDeadline ? *m_frameDeadline : frameStart) + m_minFrameTime;
    const Core::Duration afterRender = m_clock.Now();
    if (afterRender < frameStart)
    {
        // The clock went back during the frame: the subtraction would give more than a whole frame.
        m_frameDeadline.reset();
    }
    else if (afterRender < deadline)
    {
        m_clock.SleepFor(deadline - afterRender);
        m_frameDeadline = deadline;
    }
    else
    {
        // Past the target (a long frame, or a long gap before it started): no sleep, and the next counts from here. So
        // it does not catch up with shorter frames, and what runs until the next RunFrame does not add up either.
        m_frameDeadline = afterRender;
    }
}

void GameLoop::Draw()
{
    const Core::Duration start = m_clock.Now();
    m_client.Render();
    const Core::Duration time = std::max(m_clock.Now() - start, Core::Duration::zero());
    ++m_stats.draws;
    m_stats.drawTime += time;
    m_worstDraw = std::max(m_worstDraw, time);
    MU_PROFILE_FRAME();
}

void GameLoop::LogTheFrameStats()
{
    const std::optional<FrameRates> rates = m_statsLine->Update(m_clock.Now(), m_stats);
    if (!rates)
    {
        return;
    }
    m_log->Debug("frame stats: {:.1f} steps/s, {:.1f} draws/s, draw {:.2f} ms mean, {:.2f} ms worst",
                 rates->stepsPerSecond, rates->drawsPerSecond, Milliseconds(rates->meanDraw),
                 Milliseconds(m_worstDraw));
    m_worstDraw = Core::Duration::zero();
}

void GameLoop::RunSteps(int steps, Input::InputState& input)
{
    for (int step = 0; step < steps; ++step)
    {
        m_client.Step(input);
        if (step == 0)
        {
            // Like the original's first reader, which clears the low bit: the frame's second step no longer sees the
            // press, and what is held stays held.
            input.ConsumeEdges();
        }
    }
}
} // namespace Client::App
