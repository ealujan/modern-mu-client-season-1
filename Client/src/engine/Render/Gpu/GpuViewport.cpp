#include "Render/Gpu/GpuViewport.h"

#include "Core/PixelSize.h"

#include <SDL3/SDL_gpu.h>

namespace Client::Render::Gpu
{
namespace
{
// Multiplied before dividing, in double: a side that spans the whole `from` gives exactly `to`.
float Scaled(int value, int to, int from)
{
    return static_cast<float>(static_cast<double>(value) * to / from);
}
} // namespace

SDL_GPUViewport ViewportFromGl(const GpuViewport& viewport, int targetHeight)
{
    return SDL_GPUViewport{.x = static_cast<float>(viewport.x),
                           .y = static_cast<float>(targetHeight - (viewport.y + viewport.height)),
                           .w = static_cast<float>(viewport.width),
                           .h = static_cast<float>(viewport.height),
                           .min_depth = 0.0f,
                           .max_depth = 1.0f};
}

SDL_GPUViewport ScaledViewportFromGl(const GpuViewport& viewport, Core::PixelSize from, Core::PixelSize to)
{
    if (from.width <= 0 || from.height <= 0)
    {
        return ViewportFromGl(viewport, to.height);
    }
    return SDL_GPUViewport{.x = Scaled(viewport.x, to.width, from.width),
                           .y = static_cast<float>(to.height) -
                                Scaled(viewport.y + viewport.height, to.height, from.height),
                           .w = Scaled(viewport.width, to.width, from.width),
                           .h = Scaled(viewport.height, to.height, from.height),
                           .min_depth = 0.0f,
                           .max_depth = 1.0f};
}
} // namespace Client::Render::Gpu
