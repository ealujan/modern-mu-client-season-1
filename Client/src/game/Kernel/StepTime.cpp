#include "Kernel/StepTime.h"

#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Kernel/LoopTiming.h"
#include "Math/Ftol.h"
#include "Models/Animation.h"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>

namespace Client::Kernel
{
namespace
{
constexpr std::int64_t OriginalSteps = static_cast<std::int64_t>(StepRate::Original);
constexpr std::int64_t SixtySteps = static_cast<std::int64_t>(StepRate::Sixty);
constexpr std::int64_t SecondNs = Core::Duration{std::chrono::seconds{1}}.count();
constexpr std::int64_t SixtyFramesNs = SixtySteps * Models::OriginalFrameTime.count();

// 1/60 s over the 40 ms step (5/12) and over the 46.875 ms drawn frame (16/45).
struct Share
{
    std::int64_t numerator;
    std::int64_t denominator;
};
constexpr Share StepShare{OriginalSteps / std::gcd(OriginalSteps, SixtySteps),
                          SixtySteps / std::gcd(OriginalSteps, SixtySteps)};
constexpr Share FrameShare{SecondNs / std::gcd(SecondNs, SixtyFramesNs),
                           SixtyFramesNs / std::gcd(SecondNs, SixtyFramesNs)};
static_assert(StepShare.numerator == 5 && StepShare.denominator == 12);
static_assert(FrameShare.numerator == 16 && FrameShare.denominator == 45);

// 3 s at 60: whole numbers of original steps (75) and of drawn frames (64), so the references repeat.
constexpr std::int64_t ReferenceCycle = 180;
static_assert(ReferenceCycle % StepShare.denominator == 0 && ReferenceCycle % FrameShare.denominator == 0);

// At 60, a flickering light's next level every 4 steps: 67 ms, fifteen a second, between Quake's light styles (ten a
// second) and the original's 25.
constexpr std::int64_t FlickerSteps = 4;
static_assert(ReferenceCycle % FlickerSteps == 0);

// At 60, the share of a field bird's speed MuRet keeps.
constexpr Share CalmShare{3, 5};

// rand() (0x69fd70) gives 0 to 0x7fff.
constexpr std::int64_t RandomValues = 0x8000;
// Newton's method from at most twice the root, for a degree up to 45, settles within 40 steps.
constexpr int MaxNewtonSteps = 128;

constexpr float Scaled(float value, Share share)
{
    return value * (static_cast<float>(share.numerator) / static_cast<float>(share.denominator));
}

double Power(double base, std::int64_t exponent)
{
    double raised = 1.0;
    for (std::int64_t factor = 0; factor < exponent; ++factor)
    {
        raised *= base;
    }
    return raised;
}

// value^(1 / degree) by Newton's method from above, with + − × ÷ only, which IEEE 754 rounds alike on every system
// (ADR 0027 keeps the C library's pow out).
double Root(double value, std::int64_t degree)
{
    int exponent = 0;
    static_cast<void>(std::frexp(value, &exponent));
    const std::int64_t above = exponent > 0 ? (exponent + degree - 1) / degree : exponent / degree;
    double root = std::ldexp(1.0, static_cast<int>(above));
    for (int step = 0; step < MaxNewtonSteps; ++step)
    {
        const double next =
            (static_cast<double>(degree - 1) * root + value / Power(root, degree - 1)) / static_cast<double>(degree);
        if (!(next < root))
        {
            break;
        }
        root = next;
    }
    return root;
}

float Raised(float value, Share share)
{
    if (!(value > 0.0f))
    {
        return value == 0.0f ? value : std::numeric_limits<float>::quiet_NaN();
    }
    if (value == std::numeric_limits<float>::infinity())
    {
        return value;
    }
    return static_cast<float>(Power(Root(value, share.denominator), share.numerator));
}

bool Crossed(std::int64_t step, std::int64_t numerator, std::int64_t denominator)
{
    return step > 0 && step * numerator / denominator > (step - 1) * numerator / denominator;
}

// A draw of rand() below `share` of the original's 1 in `oneIn` of the 0x8000 values, rounded to the nearest.
bool DrawnBelow(std::int32_t draw, int oneIn, Share share)
{
    const std::int64_t values = share.denominator * oneIn;
    return draw < (2 * RandomValues * share.numerator + values) / (2 * values);
}
} // namespace

void StepTime::Advance() noexcept
{
    m_step = m_step % ReferenceCycle + 1;
    m_frameSinceTheDraw = m_frameSinceTheDraw || Crossed(m_step, FrameShare.numerator, FrameShare.denominator);
}

float StepTime::Rate(float perOriginalStep) const noexcept
{
    return AtTheOriginalRate() ? perOriginalStep : Scaled(perOriginalStep, StepShare);
}

double StepTime::Rate(double perOriginalStep) const noexcept
{
    return AtTheOriginalRate() ? perOriginalStep
                               : perOriginalStep * static_cast<double>(StepShare.numerator) /
                                     static_cast<double>(StepShare.denominator);
}

float StepTime::Spread(float before, float after) const noexcept
{
    return AtTheOriginalRate() ? after : before + Scaled(after - before, StepShare);
}

float StepTime::SpreadSoFar(float before, float after) const noexcept
{
    return AtTheOriginalRate() ? after
                               : before + Scaled(after - before, StepShare) * static_cast<float>(StepsSinceTheMark());
}

float StepTime::SinceTheMark() const noexcept
{
    if (AtTheOriginalRate())
    {
        return 0.0f;
    }
    return static_cast<float>(m_step * StepShare.numerator % StepShare.denominator) /
           static_cast<float>(StepShare.denominator);
}

std::int64_t StepTime::StepsSinceTheMark() const noexcept
{
    std::int64_t steps = 1;
    for (std::int64_t step = m_step;
         step > 0 && !Crossed(step, StepShare.numerator, StepShare.denominator) && steps < StepShare.denominator;
         ++steps)
        step = step > 1 ? step - 1 : ReferenceCycle;
    return steps;
}

float StepTime::CalmRate(float perOriginalStep) const noexcept
{
    return AtTheOriginalRate() ? perOriginalStep : Scaled(Scaled(perOriginalStep, StepShare), CalmShare);
}

double StepTime::LastCellReach(double reach, double stride) const noexcept
{
    if (AtTheOriginalRate())
    {
        return reach;
    }
    return Rate(stride > 0.0 && stride < reach ? stride : reach);
}

float StepTime::StrideLeft(float stride, float snapped) const noexcept
{
    if (AtTheOriginalRate() || !(snapped > 0.0f))
    {
        return stride;
    }
    return snapped < stride ? stride - snapped : 0.0f;
}

float StepTime::FrameRate(float perOriginalFrame) const noexcept
{
    return AtTheOriginalRate() ? perOriginalFrame : Scaled(perOriginalFrame, FrameShare);
}

float StepTime::Decay(float perOriginalStep) const noexcept
{
    return AtTheOriginalRate() ? perOriginalStep : Raised(perOriginalStep, StepShare);
}

float StepTime::FrameDecay(float perOriginalFrame) const noexcept
{
    return AtTheOriginalRate() ? perOriginalFrame : Raised(perOriginalFrame, FrameShare);
}

float StepTime::Approach(float share) const noexcept
{
    return AtTheOriginalRate() ? share : 1.0f - Raised(1.0f - share, StepShare);
}

double StepTime::Approach(double share) const noexcept
{
    return AtTheOriginalRate() ? share : 1.0 - static_cast<double>(Raised(static_cast<float>(1.0 - share), StepShare));
}

double StepTime::FrameApproach(double share) const noexcept
{
    return AtTheOriginalRate() ? share : 1.0 - static_cast<double>(Raised(static_cast<float>(1.0 - share), FrameShare));
}

float StepTime::Whole(float value) const noexcept
{
    return AtTheOriginalRate() ? static_cast<float>(Math::FtolLow(static_cast<double>(value))) : value;
}

bool StepTime::Chance(int oneIn, Crt::CrtRandom& random) const noexcept
{
    return Chance(oneIn, random.Next());
}

bool StepTime::Chance(int oneIn, std::int32_t draw) const noexcept
{
    return AtTheOriginalRate() ? draw % oneIn == 0 : DrawnBelow(draw, oneIn, StepShare);
}

bool StepTime::FrameChance(int oneIn, std::int32_t draw) const noexcept
{
    return AtTheOriginalRate() ? draw % oneIn == 0 : DrawnBelow(draw, oneIn, FrameShare);
}

bool StepTime::ReferenceStep() const noexcept
{
    return AtTheOriginalRate() || Crossed(m_step, StepShare.numerator, StepShare.denominator);
}

bool StepTime::FlickerTurn() const noexcept
{
    return AtTheOriginalRate() || StepsSinceTheFlicker() == 1;
}

float StepTime::FlickerSoFar(float from, float to) const noexcept
{
    return AtTheOriginalRate()
               ? to
               : from + (to - from) * (static_cast<float>(StepsSinceTheFlicker()) / static_cast<float>(FlickerSteps));
}

std::int64_t StepTime::StepsSinceTheFlicker() const noexcept
{
    return (m_step + FlickerSteps - 1) % FlickerSteps + 1;
}

bool StepTime::ReferenceFrame() const noexcept
{
    return AtTheOriginalRate() || Crossed(m_step, FrameShare.numerator, FrameShare.denominator);
}

bool StepTime::DrawnFrame() const noexcept
{
    return AtTheOriginalRate() || m_frameSinceTheDraw;
}

void StepTime::Drawn() noexcept
{
    m_frameSinceTheDraw = false;
}

FrameSubsteps StepTime::EvenFrameSteps(int perOriginalFrame) const noexcept
{
    if (AtTheOriginalRate())
    {
        return {perOriginalFrame, 1.0f};
    }
    if (m_step <= 0 || perOriginalFrame <= 0)
    {
        return {0, 1.0f};
    }
    const std::int64_t share = perOriginalFrame * FrameShare.numerator;
    const std::int64_t count = (share + FrameShare.denominator - 1) / FrameShare.denominator;
    return {static_cast<int>(count),
            static_cast<float>(static_cast<double>(share) / static_cast<double>(FrameShare.denominator * count))};
}

Core::Duration StepTime::Length() const noexcept
{
    return StepLength(m_rate);
}

std::size_t StepTime::TailPoints(std::size_t originalPoints) const noexcept
{
    if (AtTheOriginalRate())
    {
        return originalPoints;
    }
    const auto numerator = static_cast<std::size_t>(StepShare.numerator);
    const auto denominator = static_cast<std::size_t>(StepShare.denominator);
    return (originalPoints * denominator + numerator - 1) / numerator;
}

const StepTime& OriginalStepTime() noexcept
{
    static constexpr StepTime Original{};
    return Original;
}
} // namespace Client::Kernel
