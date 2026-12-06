#pragma once

#include <cstdint>

// Its own header because the loop, the command line and the config (CL3.4) read it, and none of them needs the rest
// of the loop.
namespace Client::Kernel
{
enum class PacingMode : std::uint8_t
{
    // 60 FPS, experimental (ADR 0030): the logic at 60 steps a second, one draw per step, with VSync.
    Smooth,
    // The original's (0x637700): only the drawing, the swap and the 40 ms GetTickCount wait go to the accumulator, with
    // no cap and no interpolation.
    Original,
};
} // namespace Client::Kernel
