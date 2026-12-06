#include "Kernel/StepTime.h"

#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Kernel/LoopTiming.h"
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
} // namespace

void StepTime::Advance() noexcept
{
    m_step = m_step % ReferenceCycle + 1;
}

float StepTime::Rate(float perOriginalStep) const noexcept
{
    return AtTheOriginalRate() ? perOriginalStep : Scaled(perOriginalStep, StepShare);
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

bool StepTime::Chance(int oneIn, Crt::CrtRandom& random) const noexcept
{
    if (AtTheOriginalRate())
    {
        return random.Next() % oneIn == 0;
    }
    const std::int64_t share = StepShare.denominator * oneIn;
    const std::int64_t below = (2 * RandomValues * StepShare.numerator + share) / (2 * share);
    return random.Next() < below;
}

bool StepTime::ReferenceStep() const noexcept
{
    return AtTheOriginalRate() || Crossed(m_step, StepShare.numerator, StepShare.denominator);
}

bool StepTime::ReferenceFrame() const noexcept
{
    return AtTheOriginalRate() || Crossed(m_step, FrameShare.numerator, FrameShare.denominator);
}

int StepTime::FrameSteps(int perOriginalFrame) const noexcept
{
    if (AtTheOriginalRate())
    {
        return perOriginalFrame;
    }
    if (m_step <= 0)
    {
        return 0;
    }
    const std::int64_t share = perOriginalFrame * FrameShare.numerator;
    return static_cast<int>(m_step * share / FrameShare.denominator - (m_step - 1) * share / FrameShare.denominator);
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
