#include "Render/Gpu/GpuFsr.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFullscreen.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/FsrConstants.h"
#include "Render/Gpu/SdlReason.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace Client::Render::Gpu
{
GpuFsr::GpuFsr(SDL_GPUDevice* device) : m_device(device) {}

GpuFsr::GpuFsr(GpuFsr&& other) noexcept
    : m_device(other.m_device), m_easu(std::exchange(other.m_easu, nullptr)),
      m_rcas(std::exchange(other.m_rcas, nullptr)), m_linear(std::exchange(other.m_linear, nullptr)),
      m_nearest(std::exchange(other.m_nearest, nullptr))
{
}

GpuFsr::~GpuFsr()
{
    Release();
}

void GpuFsr::Release()
{
    if (m_easu != nullptr)
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_easu);
    if (m_rcas != nullptr)
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_rcas);
    if (m_linear != nullptr)
        SDL_ReleaseGPUSampler(m_device, m_linear);
    if (m_nearest != nullptr)
        SDL_ReleaseGPUSampler(m_device, m_nearest);
}

// The shaders are released when Create returns: a pipeline keeps what it needs of them.
Core::Expected<GpuFsr, std::string> GpuFsr::Create(const GpuDevice& device, SDL_GPUTextureFormat color)
{
    auto vertex = CreateGpuShader(device, GpuProgram::FullscreenVertex);
    auto easu = CreateGpuShader(device, GpuProgram::FsrEasuFragment);
    auto rcas = CreateGpuShader(device, GpuProgram::FsrRcasFragment);
    for (const Core::Expected<GpuShader, std::string>* shader : {&vertex, &easu, &rcas})
        if (!shader->HasValue())
            return Core::Unexpected(shader->Error());
    SDL_GPUDevice* gpu = device.Device();
    GpuFsr fsr(gpu);
    fsr.m_easu = CreateFullscreenPipeline(gpu, color, vertex.Value().Get(), easu.Value().Get());
    if (fsr.m_easu == nullptr)
        return Core::Unexpected(SdlReason("no se pudo armar el pipeline de EASU"));
    fsr.m_rcas = CreateFullscreenPipeline(gpu, color, vertex.Value().Get(), rcas.Value().Get());
    if (fsr.m_rcas == nullptr)
        return Core::Unexpected(SdlReason("no se pudo armar el pipeline de RCAS"));
    fsr.m_linear = CreateClampedSampler(gpu, SDL_GPU_FILTER_LINEAR);
    fsr.m_nearest = CreateClampedSampler(gpu, SDL_GPU_FILTER_NEAREST);
    if (fsr.m_linear == nullptr || fsr.m_nearest == nullptr)
        return Core::Unexpected(SdlReason("no se pudieron crear los samplers de FSR"));
    return fsr;
}

Core::Expected<void, std::string> GpuFsr::Upscale(SDL_GPUCommandBuffer* commands, GpuFsrImage source,
                                                  GpuFsrImage target) const
{
    const std::array<std::uint32_t, 16> constants = EasuConstants(source.size, target.size);
    const SDL_GPUTextureSamplerBinding image{.texture = source.texture, .sampler = m_linear};
    return DrawFullscreen(commands, FullscreenPass{"EASU", m_easu, {&image, 1}, std::as_bytes(std::span(constants))},
                          target.texture);
}

Core::Expected<void, std::string> GpuFsr::Sharpen(SDL_GPUCommandBuffer* commands, GpuFsrImage source,
                                                  GpuFsrImage target, float stops) const
{
    const std::array<std::uint32_t, 4> constants = RcasConstants(stops);
    const SDL_GPUTextureSamplerBinding image{.texture = source.texture, .sampler = m_nearest};
    return DrawFullscreen(commands, FullscreenPass{"RCAS", m_rcas, {&image, 1}, std::as_bytes(std::span(constants))},
                          target.texture);
}
} // namespace Client::Render::Gpu
