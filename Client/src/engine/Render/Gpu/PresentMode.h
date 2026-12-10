#pragma once

#include "GpuApi.h"
#include "Platform/VSyncMode.h"

#include <SDL3/SDL_gpu.h>

#include <string>

namespace Client::Render::Gpu
{
// What the window can present with, as SDL_WindowSupportsGPUPresentMode answers. VSYNC always exists.
struct PresentModeSupport
{
    bool mailbox = false;
    bool immediate = false;
};

struct PresentModeChoice
{
    SDL_GPUPresentMode mode;
    // Empty unless the mode is not what the VSync setting asked for; the caller logs it.
    std::string note;
};

// On is VSYNC. Off is MAILBOX where the window has it, else IMMEDIATE, else VSYNC. Adaptive has no twin in SDL GPU and
// is VSYNC, with a note.
[[nodiscard]] GPU_API PresentModeChoice PresentModeFor(Platform::VSyncMode vsync, PresentModeSupport support);
} // namespace Client::Render::Gpu
