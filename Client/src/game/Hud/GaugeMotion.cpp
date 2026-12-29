#include "Hud/GaugeMotion.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Client::Hud
{
namespace
{
// A rise is a recovery from a twentieth of the maximum.
constexpr int RecoveryShare = 20;

// How far `now` is from `start` to `start + lasts`, 0 to 1. Unsigned, so a clock that wraps between them is no matter.
float ProgressAt(std::uint32_t start, std::uint32_t lasts, std::uint32_t now)
{
    const std::uint32_t gone = now - start;
    return gone >= lasts ? 1.0f : static_cast<float>(gone) / static_cast<float>(lasts);
}

float SlowingDown(float progress)
{
    const float left = 1.0f - progress;
    return 1.0f - left * left * left;
}

float SoftAtBothEnds(float progress)
{
    const float left = 1.0f - progress;
    return progress < 0.5f ? 2.0f * progress * progress : 1.0f - 2.0f * left * left;
}

// The part of a loss at `at` that still shows, 1 to 0.
float LeftOfALoss(std::uint32_t at, std::uint32_t now)
{
    if (now - at < GaugeWatch::TrailWaitMs)
        return 1.0f;
    return 1.0f - SoftAtBothEnds(ProgressAt(at + GaugeWatch::TrailWaitMs, GaugeWatch::TrailFallMs, now));
}
} // namespace

GaugeMotion GaugeWatch::Look(int value, int maximum, std::uint32_t now)
{
    value = std::clamp(value, 0, std::max(maximum, 0));
    const bool seen = m_lastLook.has_value() && now - *m_lastLook <= UnseenMs;
    m_lastLook = now;
    if (!seen || maximum != m_maximum)
        Settle(value, maximum);
    std::erase_if(m_losses, [now](const Loss& loss) { return now - loss.at >= TrailWaitMs + TrailFallMs; });
    if (m_recoveredAt && now - *m_recoveredAt >= RecoveredMs)
        m_recoveredAt.reset();
    if (value != m_value)
        Move(value, now);
    if (maximum <= 0)
        return {};
    const float shown = ShownAt(now);
    const auto whole = static_cast<float>(maximum);
    return {.fill = shown / whole,
            .trail = TrailAt(shown, now) / whole,
            .shown = static_cast<int>(std::lround(shown)),
            .recovered = m_recoveredAt.has_value()};
}

void GaugeWatch::Settle(int value, int maximum)
{
    m_value = value;
    m_maximum = maximum;
    m_lasts = 0;
    m_losses.clear();
    m_recoveredAt.reset();
}

void GaugeWatch::Move(int value, std::uint32_t now)
{
    const int change = value - m_value;
    const bool recovery = change * RecoveryShare >= m_maximum;
    m_from = ShownAt(now);
    m_start = now;
    if (change < 0)
    {
        m_lasts = FallMs;
        m_losses.push_back({.at = now, .amount = static_cast<float>(-change)});
    }
    else
    {
        m_lasts = recovery ? RecoverMs : RiseMs;
        MakeUpFor(static_cast<float>(change), now);
        if (recovery && !m_recoveredAt)
            m_recoveredAt = now;
    }
    m_value = value;
}

void GaugeWatch::MakeUpFor(float amount, std::uint32_t now)
{
    for (Loss& loss : m_losses)
    {
        const float left = LeftOfALoss(loss.at, now);
        const float back = std::min(loss.amount * left, amount);
        loss.amount = left > 0.0f ? loss.amount - back / left : 0.0f;
        amount -= back;
    }
    std::erase_if(m_losses, [](const Loss& loss) { return loss.amount <= 0.0f; });
}

float GaugeWatch::ShownAt(std::uint32_t now) const
{
    const float progress = m_lasts == 0 ? 1.0f : ProgressAt(m_start, m_lasts, now);
    const auto value = static_cast<float>(m_value);
    return progress >= 1.0f ? value : m_from + (value - m_from) * SlowingDown(progress);
}

float GaugeWatch::TrailAt(float shown, std::uint32_t now) const
{
    if (m_losses.empty())
        return shown;
    auto trail = static_cast<float>(m_value);
    for (const Loss& loss : m_losses)
        trail += loss.amount * LeftOfALoss(loss.at, now);
    return std::max(trail, shown);
}
} // namespace Client::Hud
