#pragma once

#include "Core/Expected.h"
#include "GpuApi.h"
#include "Platform/VSyncMode.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <string>
#include <string_view>

// The SDL GPU spike (docs/superpowers/specs/2026-12-08-engine-upgrade-design.md, "Spike"): throwaway, never merged.
namespace Client::Render::Gpu
{
// MURET_GPU_DRIVER and MURET_GPU_DEBUG: SDL's driver name ("vulkan", "direct3d12") or empty for SDL's own order, and
// SDL GPU's validation layers.
struct GpuDeviceOptions
{
    std::string driver;
    bool debug = false;
    Platform::VSyncMode vsync = Platform::VSyncMode::On;
};

// The SDL GPU device with the window claimed. The window outlives it.
class GPU_API GpuDevice
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuDevice>, std::string>
    Create(SDL_Window* window, const GpuDeviceOptions& options);

    GpuDevice(const GpuDevice&) = delete;
    GpuDevice& operator=(const GpuDevice&) = delete;
    GpuDevice(GpuDevice&&) = delete;
    GpuDevice& operator=(GpuDevice&&) = delete;
    ~GpuDevice();

    [[nodiscard]] SDL_GPUDevice* Device() const;
    [[nodiscard]] SDL_Window* Window() const;
    // SPIR-V on Vulkan, DXIL on Direct3D 12: the blobs of GpuShaderBlobs.h the device takes.
    [[nodiscard]] SDL_GPUShaderFormat ShaderFormat() const;
    [[nodiscard]] SDL_GPUTextureFormat SwapchainFormat() const;
    [[nodiscard]] std::string_view Driver() const;
    // The present mode the swapchain got, as the window's VSync.
    [[nodiscard]] Platform::VSyncMode VSync() const;

private:
    GpuDevice(SDL_GPUDevice* device, SDL_Window* window, SDL_GPUShaderFormat format, Platform::VSyncMode vsync);

    SDL_GPUDevice* m_device;
    SDL_Window* m_window;
    SDL_GPUShaderFormat m_format;
    Platform::VSyncMode m_vsync;
};
} // namespace Client::Render::Gpu
