#include "Render/Gpu/GpuFrameFailures.h"

#include "Core/IClock.h"
#include "Core/Log.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Render::Gpu
{
GpuFrameFailures::GpuFrameFailures(Core::IClock& clock, Core::Log& log) : m_clock(clock), m_log(log) {}

void GpuFrameFailures::Failed(std::string_view why)
{
    const Core::Duration now = m_clock.Now();
    if (!m_streakStart.has_value() || now - m_lastFailure > StreakGap)
    {
        m_streakStart = now;
        m_firstWhy = why;
    }
    m_lastFailure = now;
    Log(why, now);
}

void GpuFrameFailures::Drew()
{
    m_streakStart.reset();
    m_firstWhy.clear();
}

void GpuFrameFailures::Skipped()
{
    // Nothing to keep: the window shows nothing, and nothing failed.
}

std::optional<std::string> GpuFrameFailures::Lost() const
{
    if (!m_streakStart.has_value() || m_lastFailure - *m_streakStart < LostAfter)
    {
        return std::nullopt;
    }
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(m_lastFailure - *m_streakStart);
    return std::format("SDL GPU dejó de dibujar hace {} s: {}. Probá con [Video] Renderer = opengl", seconds.count(),
                       m_firstWhy);
}

void GpuFrameFailures::Log(std::string_view why, Core::Duration now)
{
    const auto found = m_reasons.find(why);
    if (found == m_reasons.end())
    {
        Remember(why, now);
        m_log.Error("{}", why);
        return;
    }
    Reason& reason = found->second;
    ++reason.unlogged;
    if (now - reason.loggedAt < RepeatInterval)
    {
        return;
    }
    m_log.Error("{} (se repitió {} veces)", why, reason.unlogged);
    reason = Reason{.loggedAt = now};
}

void GpuFrameFailures::Remember(std::string_view why, Core::Duration now)
{
    if (m_reasons.size() >= MostReasons)
    {
        const auto oldest =
            std::ranges::min_element(m_reasons, {}, [](const auto& entry) { return entry.second.loggedAt; });
        m_reasons.erase(oldest);
    }
    m_reasons.emplace(why, Reason{.loggedAt = now});
}
} // namespace Client::Render::Gpu
