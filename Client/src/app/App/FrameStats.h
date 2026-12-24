#pragma once

#include "Core/IClock.h"

#include <cstdint>

// What the loop counts since it started (CL3.2), which --stats and the frame stats line (ADR 0030) average.
namespace Client::App
{
struct FrameStats
{
    std::uint64_t frames = 0;
    std::uint64_t steps = 0;
    // The frames over MaxFrameTime that were clamped.
    std::uint64_t clampedFrames = 0;
    // FixedStep::Accumulated().
    Core::Duration accumulated{};
    // The frames that drew, and how long their Render took in all.
    std::uint64_t draws = 0;
    Core::Duration drawTime{};
};
} // namespace Client::App
