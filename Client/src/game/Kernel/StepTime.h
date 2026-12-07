#pragma once

#include "Core/IClock.h"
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
// Equal steps run once per original drawn frame (a cloth's five of 0x455190): how many this step runs, and how long
// each is against the original's.
struct FrameSubsteps
{
    int count = 0;
    float length = 1.0f;
};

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
    // The same for an amount the original keeps unrounded in a register.
    [[nodiscard]] double Rate(double perOriginalStep) const noexcept;
    // Once per original drawn frame: × 16/45 at 60.
    [[nodiscard]] float FrameRate(float perOriginalFrame) const noexcept;
    // A factor applied once per original step: ^ 5/12 at 60.
    [[nodiscard]] float Decay(float perOriginalStep) const noexcept;
    [[nodiscard]] float FrameDecay(float perOriginalFrame) const noexcept;
    // What one original step changed, from `before` to `after`, taken in one step: `after` at 25; at 60 its 5/12, so
    // the steps up to the next 40 ms mark go on at the same rate.
    [[nodiscard]] float Spread(float before, float after) const noexcept;
    // Where the steps since the last mark, that one included, have taken a value its own step on that mark moved from
    // `before` to `after`: `after` at 25; at 60 its 5/12 on the mark and 5/12 more in each step after it, as Spread and
    // Rate take what they spread.
    [[nodiscard]] float SpreadSoFar(float before, float after) const noexcept;
    // The share of an original step the time base has gone past its last 40 ms mark: 0 at 25; at 60 5/12 more in each
    // step and one whole less on each mark, so a place the original's own step takes on the mark can be taken where
    // each step stands in time.
    [[nodiscard]] float SinceTheMark() const noexcept;
    // MuRet's own at 60 (ADR 0030): a field bird's flight or turn in a step: the amount itself at 25; at 60 three
    // fifths of Rate, so the birds fly the original's paths at 60 % of its speed.
    [[nodiscard]] float CalmRate(float perOriginalStep) const noexcept;
    // How near the last cell of its walk a walker must be to be put on it, for one that walks `stride` units an
    // original step: `reach` at 25; at 60 Rate of the shorter of the two, so the snap is no longer than one step.
    [[nodiscard]] double LastCellReach(double reach, double stride) const noexcept;
    // What a walker put on its last cell walks on in the same step, of the `stride` one step walks: all of it at 25;
    // at 60 what the `snapped` way left, so that step walks one stride in all.
    [[nodiscard]] float StrideLeft(float stride, float snapped) const noexcept;
    // A share of the gap to a target closed once per original step (an alpha's 0.1, a slide's): the share itself at 25;
    // at 60 1 − (1 − share)^(5/12), so the remainder after the same time is the original's.
    [[nodiscard]] float Approach(float share) const noexcept;
    [[nodiscard]] double Approach(double share) const noexcept;
    // The same once per original drawn frame.
    [[nodiscard]] double FrameApproach(double share) const noexcept;
    // A value the original keeps in whole units through ftol (a fauna angle): truncated at 25, as it is at 60, where a
    // step's share of a turn is a fraction.
    [[nodiscard]] float Whole(float value) const noexcept;
    // rand() % oneIn == 0 once per original step. At 60, one draw below 5/12 of the original's share of the 0x8000
    // values, so the events per second and the mean wait are the original's.
    [[nodiscard]] bool Chance(int oneIn, Crt::CrtRandom& random) const noexcept;
    // The same with the draw already taken.
    [[nodiscard]] bool Chance(int oneIn, std::int32_t draw) const noexcept;
    // rand() % oneIn == 0 once per original drawn frame (a fountain's breath), taken in every draw: the modulo at 25;
    // at 60, where a draw is a step, one draw below 16/45 of the original's share, so the events per second are the
    // original's.
    [[nodiscard]] bool FrameChance(int oneIn, std::int32_t draw) const noexcept;
    // Whether this step crossed a 40 ms, or a 46.875 ms, mark of game time: what a hidden counter counts. Always at 25.
    [[nodiscard]] bool ReferenceStep() const noexcept;
    [[nodiscard]] bool ReferenceFrame() const noexcept;
    // Whether a light the original draws again in every step to flicker (a fire's, a lamp's, a window's) takes the
    // level drawn in this step: always at 25; at 60 every 4 steps, fifteen levels a second, so it does not shimmer at
    // the display's rate.
    [[nodiscard]] bool FlickerTurn() const noexcept;
    // Where that light stands between the level it showed on its last turn and the one it took there: `to` at 25; at
    // 60 a quarter of the way more in each step from the turn, that one included.
    [[nodiscard]] float FlickerSoFar(float from, float to) const noexcept;
    // Whether the steps since the last draw crossed a 46.875 ms mark: the draw stands for one of the original's drawn
    // frames, for what the original emits, sounds or counts once per frame. Every draw is one at 25.
    [[nodiscard]] bool DrawnFrame() const noexcept;
    // Once after each draw.
    void Drawn() noexcept;
    // Of `perOriginalFrame` equal steps done once per original drawn frame: all of them, whole, at 25; at 60 the same
    // count on every step, each shortened so they simulate 16/45 of a frame (two of 8/9 for five). The motion stays
    // even and 3 s simulate the original's 64 frames.
    [[nodiscard]] FrameSubsteps EvenFrameSteps(int perOriginalFrame) const noexcept;
    // The wall time a step stands for, for what the original advances by a clock in each step (a window's countdown):
    // its 40 ms, or 1/60 s.
    [[nodiscard]] Core::Duration Length() const noexcept;
    // A tail of `originalPoints`, one per step, spans the same time with × 12/5 of them, rounded up.
    [[nodiscard]] std::size_t TailPoints(std::size_t originalPoints) const noexcept;

private:
    [[nodiscard]] constexpr bool AtTheOriginalRate() const noexcept
    {
        return m_rate == StepRate::Original;
    }
    // The steps since the last 40 ms mark, that one included.
    [[nodiscard]] std::int64_t StepsSinceTheMark() const noexcept;
    // The steps since the last flicker turn, that one included.
    [[nodiscard]] std::int64_t StepsSinceTheFlicker() const noexcept;

    StepRate m_rate;
    // The steps since the time base started, from 1 after the first Advance, wrapping every ReferenceCycle.
    std::int64_t m_step = 0;
    bool m_frameSinceTheDraw = false;
};

// The original's: one step of 40 ms whatever the pace, for what a packet advances once, and the world's before the app
// lends its own.
[[nodiscard]] GAME_API const StepTime& OriginalStepTime() noexcept;
} // namespace Client::Kernel
