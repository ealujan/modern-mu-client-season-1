#include "Render/Gpu/GpuDevice.h"

#include "Core/Expected.h"
#include "Platform/VSyncMode.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <string>
#include <string_view>

namespace Client::Render::Gpu
{
namespace
{
// VSync On waits for the refresh; Adaptive is MAILBOX where the window has it (no tearing, no wait), else VSYNC; Off is
// IMMEDIATE where it exists. VSYNC always exists.
SDL_GPUPresentMode PresentModeFor(SDL_GPUDevice* device, SDL_Window* window, Platform::VSyncMode vsync)
{
    const auto supports = [device, window](SDL_GPUPresentMode mode)
    { return SDL_WindowSupportsGPUPresentMode(device, window, mode); };
    if (vsync == Platform::VSyncMode::Off && supports(SDL_GPU_PRESENTMODE_IMMEDIATE))
        return SDL_GPU_PRESENTMODE_IMMEDIATE;
    if (vsync != Platform::VSyncMode::On && supports(SDL_GPU_PRESENTMODE_MAILBOX))
        return SDL_GPU_PRESENTMODE_MAILBOX;
    return SDL_GPU_PRESENTMODE_VSYNC;
}

Platform::VSyncMode VSyncOf(SDL_GPUPresentMode mode)
{
    switch (mode)
    {
    case SDL_GPU_PRESENTMODE_IMMEDIATE:
        return Platform::VSyncMode::Off;
    case SDL_GPU_PRESENTMODE_MAILBOX:
        return Platform::VSyncMode::Adaptive;
    case SDL_GPU_PRESENTMODE_VSYNC:
        break;
    }
    return Platform::VSyncMode::On;
}
} // namespace

GpuDevice::GpuDevice(SDL_GPUDevice* device, SDL_Window* window, SDL_GPUShaderFormat format, Platform::VSyncMode vsync)
    : m_device(device), m_window(window), m_format(format), m_vsync(vsync)
{
}

Core::Expected<std::unique_ptr<GpuDevice>, std::string> GpuDevice::Create(SDL_Window* window,
                                                                          const GpuDeviceOptions& options)
{
    SDL_GPUDevice* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL, options.debug,
                                                options.driver.empty() ? nullptr : options.driver.c_str());
    if (device == nullptr)
        return Core::Unexpected(std::string("no se pudo crear el dispositivo de SDL GPU: ") + SDL_GetError());
    const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    const SDL_GPUShaderFormat format = (formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0  ? SDL_GPU_SHADERFORMAT_SPIRV
                                       : (formats & SDL_GPU_SHADERFORMAT_DXIL) != 0 ? SDL_GPU_SHADERFORMAT_DXIL
                                                                                    : SDL_GPU_SHADERFORMAT_INVALID;
    if (format == SDL_GPU_SHADERFORMAT_INVALID)
    {
        SDL_DestroyGPUDevice(device);
        return Core::Unexpected(std::string("el driver de SDL GPU no toma SPIR-V ni DXIL"));
    }
    if (!SDL_ClaimWindowForGPUDevice(device, window))
    {
        std::string error = std::string("SDL GPU no pudo tomar la ventana: ") + SDL_GetError();
        SDL_DestroyGPUDevice(device);
        return Core::Unexpected(std::move(error));
    }
    const SDL_GPUPresentMode mode = PresentModeFor(device, window, options.vsync);
    if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode))
    {
        std::string error = std::string("SDL GPU no aceptó el modo de presentación: ") + SDL_GetError();
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyGPUDevice(device);
        return Core::Unexpected(std::move(error));
    }
    return std::unique_ptr<GpuDevice>(new GpuDevice(device, window, format, VSyncOf(mode)));
}

GpuDevice::~GpuDevice()
{
    SDL_WaitForGPUIdle(m_device);
    SDL_ReleaseWindowFromGPUDevice(m_device, m_window);
    SDL_DestroyGPUDevice(m_device);
}

SDL_GPUDevice* GpuDevice::Device() const
{
    return m_device;
}

SDL_Window* GpuDevice::Window() const
{
    return m_window;
}

SDL_GPUShaderFormat GpuDevice::ShaderFormat() const
{
    return m_format;
}

SDL_GPUTextureFormat GpuDevice::SwapchainFormat() const
{
    return SDL_GetGPUSwapchainTextureFormat(m_device, m_window);
}

std::string_view GpuDevice::Driver() const
{
    const char* name = SDL_GetGPUDeviceDriver(m_device);
    return name != nullptr ? std::string_view(name) : std::string_view("?");
}

Platform::VSyncMode GpuDevice::VSync() const
{
    return m_vsync;
}
} // namespace Client::Render::Gpu
