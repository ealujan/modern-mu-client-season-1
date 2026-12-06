#pragma once

#include "GameApi.h"
#include "Kernel/LoopTiming.h"

#include <cstddef>
#include <cstdint>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

// The time base of the logic steps (ADR 0030, Decision 4): how an amount the original advances once per 40 ms step, or
// once per 46.875 ms drawn frame, advances in one step of the running rate. At the original's 25 steps every function
// returns its argument; at 60 each one converts by its class, so the wall time is the original's.
namespace Client::Kernel
{
class GAME_API StepTime
{
public:
    constexpr explicit StepTime(StepRate rate = StepRate::Original) noexcept : m_rate(rate) {}

    // Once per step, before the step's stages.
    void Advance() noexcept;

    [[nodiscard]] constexpr StepRate StepsPerSecond() const noexcept
    {
        return m_rate;
    }
    // An amount added once per original step (a walk, a spin, a key speed): × 5/12 at 60.
    [[nodiscard]] float Rate(float perOriginalStep) const noexcept;
    // Once per original drawn frame: × 16/45 at 60.
    [[nodiscard]] float FrameRate(float perOriginalFrame) const noexcept;
    // A factor applied once per original step: ^ 5/12 at 60.
    [[nodiscard]] float Decay(float perOriginalStep) const noexcept;
    [[nodiscard]] float FrameDecay(float perOriginalFrame) const noexcept;
    // rand() % oneIn == 0 once per original step. At 60, one draw below 5/12 of the original's share of the 0x8000
    // values, so the events per second and the mean wait are the original's.
    [[nodiscard]] bool Chance(int oneIn, Crt::CrtRandom& random) const noexcept;
    // Whether this step crossed a 40 ms, or a 46.875 ms, mark of game time: what a hidden counter counts. Always at 25.
    [[nodiscard]] bool ReferenceStep() const noexcept;
    [[nodiscard]] bool ReferenceFrame() const noexcept;
    // Of `perOriginalFrame` whole things done once per original drawn frame, how many this step does: all at 25; at 60
    // 16/45 of them, carried, so 3 s do the original's 64 frames' worth.
    [[nodiscard]] int FrameSteps(int perOriginalFrame) const noexcept;
    // A tail of `originalPoints`, one per step, spans the same time with × 12/5 of them, rounded up.
    [[nodiscard]] std::size_t TailPoints(std::size_t originalPoints) const noexcept;

private:
    [[nodiscard]] constexpr bool AtTheOriginalRate() const noexcept
    {
        return m_rate == StepRate::Original;
    }

    StepRate m_rate;
    // The steps since the time base started, from 1 after the first Advance, wrapping every ReferenceCycle.
    std::int64_t m_step = 0;
};

// The original's: one step of 40 ms whatever the pace, for what a packet advances once, and the world's before the app
// lends its own.
[[nodiscard]] GAME_API const StepTime& OriginalStepTime() noexcept;
} // namespace Client::Kernel
