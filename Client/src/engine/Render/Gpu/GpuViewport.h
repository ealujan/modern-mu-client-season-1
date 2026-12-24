#pragma once

#include "Core/PixelSize.h"
#include "GpuApi.h"

#include <SDL3/SDL_gpu.h>

namespace Client::Render::Gpu
{
// GL's glViewport numbers, unchanged: x and y from the BOTTOM-left of the target. The replay turns them into SDL GPU's
// top-left viewport.
struct GpuViewport
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    friend bool operator==(const GpuViewport&, const GpuViewport&) = default;
};

// On a target `targetHeight` pixels high: GL's y counts from the bottom, SDL GPU's from the top. Depth 0 to 1.
[[nodiscard]] GPU_API SDL_GPUViewport ViewportFromGl(const GpuViewport& viewport, int targetHeight);
// A viewport of a `from`-sized target on a `to`-sized one, the render scale's: each side and offset times the target's
// ratio on its axis, in floats, so a viewport that touches a border of `from` touches the same border of `to`.
[[nodiscard]] GPU_API SDL_GPUViewport ScaledViewportFromGl(const GpuViewport& viewport, Core::PixelSize from,
                                                           Core::PixelSize to);
} // namespace Client::Render::Gpu
