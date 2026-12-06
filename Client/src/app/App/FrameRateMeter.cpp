#include "App/FrameRateMeter.h"

#include "App/FrameStats.h"
#include "Core/IClock.h"

#include <chrono>
#include <cstdint>
#include <optional>

namespace Client::App
{
FrameRateMeter::FrameRateMeter(Core::Duration start, Core::Duration interval) : m_last(start), m_interval(interval) {}

std::optional<FrameRates> FrameRateMeter::Update(Core::Duration now, const FrameStats& stats)
{
    const Core::Duration elapsed = now - m_last;
    if (elapsed < m_interval)
    {
        return std::nullopt;
    }
    const double seconds = std::chrono::duration<double>(elapsed).count();
    const std::uint64_t draws = stats.draws - m_draws;
    const FrameRates rates{.framesPerSecond = static_cast<double>(stats.frames - m_frames) / seconds,
                           .stepsPerSecond = static_cast<double>(stats.steps - m_steps) / seconds,
                           .drawsPerSecond = static_cast<double>(draws) / seconds,
                           .meanDraw = draws == 0 ? Core::Duration::zero()
                                                  : (stats.drawTime - m_drawTime) / static_cast<std::int64_t>(draws)};
    m_last = now;
    m_frames = stats.frames;
    m_steps = stats.steps;
    m_draws = stats.draws;
    m_drawTime = stats.drawTime;
    return rates;
}
} // namespace Client::App
