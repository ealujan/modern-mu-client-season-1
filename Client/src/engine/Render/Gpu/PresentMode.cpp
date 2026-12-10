#include "Render/Gpu/PresentMode.h"

#include "Platform/VSyncMode.h"

#include <SDL3/SDL_gpu.h>

#include <string>

namespace Client::Render::Gpu
{
namespace
{
PresentModeChoice OffFor(PresentModeSupport support)
{
    if (support.mailbox)
    {
        return {SDL_GPU_PRESENTMODE_MAILBOX, {}};
    }
    if (support.immediate)
    {
        return {SDL_GPU_PRESENTMODE_IMMEDIATE, {}};
    }
    return {SDL_GPU_PRESENTMODE_VSYNC, "el driver no tiene presentación sin espera: se usa VSync"};
}
} // namespace

PresentModeChoice PresentModeFor(Platform::VSyncMode vsync, PresentModeSupport support)
{
    switch (vsync)
    {
    case Platform::VSyncMode::Off:
        return OffFor(support);
    case Platform::VSyncMode::Adaptive:
        return {SDL_GPU_PRESENTMODE_VSYNC, "SDL GPU no tiene VSync adaptativo: se usa VSync"};
    case Platform::VSyncMode::On:
        break;
    }
    return {SDL_GPU_PRESENTMODE_VSYNC, {}};
}
} // namespace Client::Render::Gpu
