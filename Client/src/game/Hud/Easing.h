#pragma once

#include <cstdint>

// How far something that moves has gone, 0 to 1, for what the interface slides by GetTickCount's clock.
namespace Client::Hud
{
// How far `now` is into the `lasts` ms that start `wait` after `start`. Unsigned, so a clock that wraps between them is
// no matter.
[[nodiscard]] inline float ProgressAt(std::uint32_t start, std::uint32_t lasts, std::uint32_t now,
                                      std::uint32_t wait = 0)
{
    const std::uint32_t gone = now - start;
    if (gone < wait)
        return 0.0f;
    return gone - wait >= lasts ? 1.0f : static_cast<float>(gone - wait) / static_cast<float>(lasts);
}

[[nodiscard]] inline float SlowingDown(float progress)
{
    const float left = 1.0f - progress;
    return 1.0f - left * left * left;
}

[[nodiscard]] inline float SoftAtBothEnds(float progress)
{
    const float left = 1.0f - progress;
    return progress < 0.5f ? 2.0f * progress * progress : 1.0f - 2.0f * left * left;
}

[[nodiscard]] inline float Smooth(float progress)
{
    return progress * progress * (3.0f - 2.0f * progress);
}
} // namespace Client::Hud
