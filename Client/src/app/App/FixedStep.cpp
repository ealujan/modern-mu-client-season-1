#include "App/FixedStep.h"

#include "Kernel/LoopTiming.h"
#include "Core/IClock.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace Client::App
{
namespace
{
constexpr std::int64_t Second = Core::Duration{std::chrono::seconds{1}}.count();
} // namespace

FixedStep::FixedStep(Kernel::StepRate rate) : m_rate(static_cast<std::int64_t>(rate)) {}

int FixedStep::Advance(Core::Duration frameTime)
{
    // A clock that goes backwards cannot leave the accumulator negative: the frame counts 0.
    frameTime = std::max(frameTime, Core::Duration::zero());
    m_lastFrameWasClamped = frameTime > Kernel::MaxFrameTime;
    frameTime = std::min(frameTime, Kernel::MaxFrameTime);

    m_accumulated += frameTime.count() * m_rate;
    // With the cap, the accumulator stays below MaxFrameTime + one step: one second of steps at most.
    const std::int64_t steps = m_accumulated / Second;
    m_accumulated -= steps * Second;
    return static_cast<int>(steps);
}

float FixedStep::Alpha() const
{
    // A double is precise enough for a step's nanoseconds; the resulting float can round to 1, and the clamp keeps it
    // below.
    const double fraction = static_cast<double>(m_accumulated) / static_cast<double>(Second);
    return std::min(static_cast<float>(fraction), std::nextafter(1.0f, 0.0f));
}

Core::Duration FixedStep::Accumulated() const
{
    return Core::Duration{m_accumulated / m_rate};
}

Core::Duration FixedStep::UntilTheNextStep() const
{
    return Core::Duration{(Second - m_accumulated + m_rate - 1) / m_rate};
}

bool FixedStep::LastFrameWasClamped() const
{
    return m_lastFrameWasClamped;
}
} // namespace Client::App
