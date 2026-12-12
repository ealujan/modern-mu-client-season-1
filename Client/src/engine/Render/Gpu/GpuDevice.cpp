#include "Render/Gpu/GpuDevice.h"

#include "Core/Expected.h"
#include "Platform/VSyncMode.h"
#include "Render/Gpu/PresentMode.h"
#include "Render/RendererChoice.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Render::Gpu
{
namespace
{
constexpr SDL_GPUShaderFormat AcceptedFormats = SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL;

SDL_GPUShaderFormat FormatOf(SDL_GPUDevice* device)
{
    const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0)
    {
        return SDL_GPU_SHADERFORMAT_SPIRV;
    }
    if ((formats & SDL_GPU_SHADERFORMAT_DXIL) != 0)
    {
        return SDL_GPU_SHADERFORMAT_DXIL;
    }
    return SDL_GPU_SHADERFORMAT_INVALID;
}

PresentModeSupport SupportOf(SDL_GPUDevice* device, SDL_Window* window)
{
    return {.mailbox = SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_MAILBOX),
            .immediate = SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_IMMEDIATE)};
}

Platform::VSyncMode VSyncOf(SDL_GPUPresentMode mode)
{
    switch (mode)
    {
    case SDL_GPU_PRESENTMODE_IMMEDIATE:
    case SDL_GPU_PRESENTMODE_MAILBOX:
        return Platform::VSyncMode::Off;
    case SDL_GPU_PRESENTMODE_VSYNC:
        break;
    }
    return Platform::VSyncMode::On;
}

std::string DriverText(GpuDriver driver)
{
    const std::string_view name = GpuDriverName(driver);
    return name.empty() ? std::string("automático") : std::string(name);
}
} // namespace

GpuDevice::GpuDevice(SDL_GPUDevice* device, SDL_Window* window, SDL_GPUShaderFormat format, Platform::VSyncMode vsync,
                     std::string vsyncNote)
    : m_device(device), m_window(window), m_format(format), m_vsync(vsync), m_vsyncNote(std::move(vsyncNote))
{
}

Core::Expected<std::unique_ptr<GpuDevice>, std::string> GpuDevice::Create(SDL_Window* window,
                                                                          const GpuDeviceOptions& options)
{
    const std::string driverName(GpuDriverName(options.driver));
    SDL_GPUDevice* device =
        SDL_CreateGPUDevice(AcceptedFormats, options.validation, driverName.empty() ? nullptr : driverName.c_str());
    if (device == nullptr)
    {
        return Core::Unexpected("no se pudo crear el dispositivo de SDL GPU (driver " + DriverText(options.driver) +
                                "): " + SDL_GetError());
    }
    const SDL_GPUShaderFormat format = FormatOf(device);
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
    PresentModeChoice choice = PresentModeFor(options.vsync, SupportOf(device, window));
    if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, choice.mode))
    {
        std::string error = std::string("SDL GPU no aceptó el modo de presentación: ") + SDL_GetError();
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyGPUDevice(device);
        return Core::Unexpected(std::move(error));
    }
    return std::unique_ptr<GpuDevice>(
        new GpuDevice(device, window, format, VSyncOf(choice.mode), std::move(choice.note)));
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

const std::string& GpuDevice::VSyncNote() const
{
    return m_vsyncNote;
}

void GpuDevice::SetVSync(Platform::VSyncMode vsync, SwapchainParametersFunction setParameters)
{
    PresentModeChoice choice = PresentModeFor(vsync, SupportOf(m_device, m_window));
    if (!setParameters(m_device, m_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, choice.mode))
    {
        m_vsyncNote = std::string("SDL GPU no aceptó el modo de presentación: ") + SDL_GetError();
        return;
    }
    m_vsync = VSyncOf(choice.mode);
    m_vsyncNote = std::move(choice.note);
}
} // namespace Client::Render::Gpu
