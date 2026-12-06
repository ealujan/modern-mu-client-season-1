#pragma once

#include "Core/IClock.h"
#include "Kernel/LoopTiming.h"

#include <cstdint>

// The normal mode's fixed step (CL3.2, D-C4): a time accumulator spent LogicStep at a time, capped at MaxFrameTime,
// and the alpha to interpolate the drawing between the last step and the next. It starts at 0: its tests count the
// exact steps per simulated second.
namespace Client::App
{
class FixedStep
{
public:
    // Steps of 1 / rate s, counted exactly: the accumulator holds nanoseconds × rate and a step spends 10^9 of them, so
    // 1/60 s leaves no rounding (ADR 0030).
    explicit FixedStep(Kernel::StepRate rate = Kernel::StepRate::Original);

    // Adds the frame (negative counts 0; more than MaxFrameTime counts MaxFrameTime; exactly MaxFrameTime is not
    // clamped) and returns how many steps run.
    int Advance(Core::Duration frameTime);
    // accumulated / step, clamped to std::nextafter(1.0f, 0.0f): with 39999999 ns the float would round to 1.
    [[nodiscard]] float Alpha() const;
    [[nodiscard]] Core::Duration Accumulated() const;
    // How long until the next step is due, rounded up to the nanosecond.
    [[nodiscard]] Core::Duration UntilTheNextStep() const;
    [[nodiscard]] bool LastFrameWasClamped() const;

private:
    std::int64_t m_rate;
    // Nanoseconds × m_rate, below one second's nanoseconds after each Advance.
    std::int64_t m_accumulated = 0;
    bool m_lastFrameWasClamped = false;
};
} // namespace Client::App
