#pragma once

#include "Core/Expected.h"
#include "GpuApi.h"
#include "Platform/VSyncMode.h"
#include "Render/RendererChoice.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <string>
#include <string_view>

// ADR 0034. SDL's GPU API is seen only from this folder; the rest of the client gets the window's SDL_Window* from
// Platform and nothing else of SDL's.
namespace Client::Render::Gpu
{
// SDL's validation layers in builds that assert, off in release ones.
#ifdef NDEBUG
inline constexpr bool GpuValidationByDefault = false;
#else
inline constexpr bool GpuValidationByDefault = true;
#endif

// SDL_SetGPUSwapchainParameters, which GpuDevice::SetVSync calls, so the tests can pass a double.
// SDLCALL comes from SDL_begin_code.h, which no file can include on its own.
// NOLINTNEXTLINE(misc-include-cleaner)
using SwapchainParametersFunction = bool(SDLCALL*)(SDL_GPUDevice* device, SDL_Window* window,
                                                   SDL_GPUSwapchainComposition composition, SDL_GPUPresentMode mode);

struct GpuDeviceOptions
{
    // Auto lets SDL pick.
    GpuDriver driver = GpuDriver::Auto;
    bool validation = GpuValidationByDefault;
    Platform::VSyncMode vsync = Platform::VSyncMode::On;
};

// The SDL GPU device with the window claimed. The window outlives it.
class GPU_API GpuDevice
{
public:
    // Takes SPIR-V or DXIL, claims the window, and sets the swapchain to SDR and the present mode PresentModeFor gives.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuDevice>, std::string>
    Create(SDL_Window* window, const GpuDeviceOptions& options);

    GpuDevice(const GpuDevice&) = delete;
    GpuDevice& operator=(const GpuDevice&) = delete;
    GpuDevice(GpuDevice&&) = delete;
    GpuDevice& operator=(GpuDevice&&) = delete;
    // Waits for the GPU, releases the window and destroys the device.
    ~GpuDevice();

    [[nodiscard]] SDL_GPUDevice* Device() const;
    // The window it claimed, whose swapchain texture a frame takes.
    [[nodiscard]] SDL_Window* Window() const;
    // SPIR-V where the device takes it, else DXIL: the blobs the shaders are made from.
    [[nodiscard]] SDL_GPUShaderFormat ShaderFormat() const;
    [[nodiscard]] SDL_GPUTextureFormat SwapchainFormat() const;
    // SDL's name of the driver the device got ("vulkan", "direct3d12").
    [[nodiscard]] std::string_view Driver() const;
    // The VSync the swapchain got, which is not the one asked for when the driver lacks the present mode.
    [[nodiscard]] Platform::VSyncMode VSync() const;
    // Why VSync() is not what was asked for; empty if it is.
    [[nodiscard]] const std::string& VSyncNote() const;
    // Sets the swapchain's present mode again, as Create does, through `setParameters`. If it refuses the mode the old
    // one stays and the note says why.
    void SetVSync(Platform::VSyncMode vsync,
                  SwapchainParametersFunction setParameters = &SDL_SetGPUSwapchainParameters);

private:
    GpuDevice(SDL_GPUDevice* device, SDL_Window* window, SDL_GPUShaderFormat format, Platform::VSyncMode vsync,
              std::string vsyncNote);

    SDL_GPUDevice* m_device;
    SDL_Window* m_window;
    SDL_GPUShaderFormat m_format;
    Platform::VSyncMode m_vsync;
    std::string m_vsyncNote;
};
} // namespace Client::Render::Gpu
