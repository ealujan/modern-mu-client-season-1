#pragma once

#include "Core/IClock.h"

#include <cstdint>

namespace Client::Render::Frame
{
// What the frames sent to the backend since the last TakeCounts (--stats): the presented frames and each kind of
// batch's flushes, vertices and draws, the GPU's time of the frames whose timer query has come back, and the time spent
// presenting.
struct FrameCounts
{
    std::uint64_t frames = 0;
    std::uint64_t modelFlushes = 0;
    std::uint64_t modelVertices = 0;
    std::uint64_t modelDraws = 0;
    std::uint64_t spriteFlushes = 0;
    std::uint64_t spriteVertices = 0;
    std::uint64_t spriteDraws = 0;
    // GL_TIME_ELAPSED from BeginFrame to Present, summed over the frames that were timed: a frame's result comes up to
    // GpuQueryRingSize - 1 frames late, and a frame whose query was still busy is not timed.
    Core::Duration gpuTime{};
    std::uint64_t gpuTimedFrames = 0;
    // The time spent presenting: the swap, on OpenGL.
    Core::Duration presentTime{};
};
} // namespace Client::Render::Frame
