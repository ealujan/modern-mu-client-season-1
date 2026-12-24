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
    // The skinned draws the model batches held (GPU skinning, or their CPU expansion) and the bytes of the bone
    // palettes they were recorded with.
    std::uint64_t skinnedDraws = 0;
    std::uint64_t paletteBytes = 0;
    std::uint64_t spriteFlushes = 0;
    std::uint64_t spriteVertices = 0;
    std::uint64_t spriteDraws = 0;
    // The GPU's time from BeginFrame to Present, summed over the frames that were timed. A backend reads it back from
    // the GPU some frames late and skips a frame whose result is not ready yet; one without GPU timing (SDL GPU has no
    // timer queries) leaves it, and gpuTimedFrames, at zero.
    Core::Duration gpuTime{};
    std::uint64_t gpuTimedFrames = 0;
    // The time spent presenting: the swap, on OpenGL.
    Core::Duration presentTime{};
};
} // namespace Client::Render::Frame
