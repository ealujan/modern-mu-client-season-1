#include "Render/Gpu/GpuFsr.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaders.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <string>
#include <utility>

namespace Client::Render::Gpu
{
namespace
{
// No vertex buffer: Shaders/Fullscreen.vert.hlsl makes the triangle from the vertex numbers.
SDL_GPUGraphicsPipeline* CreateFullscreenPipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                                                  SDL_GPUShader* vertex, SDL_GPUShader* fragment)
{
    SDL_GPUColorTargetDescription color{};
    color.format = format;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex;
    info.fragment_shader = fragment;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.target_info.color_target_descriptions = &color;
    info.target_info.num_color_targets = 1;
    return SDL_CreateGPUGraphicsPipeline(device, &info);
}

SDL_GPUSampler* CreateClampedSampler(SDL_GPUDevice* device, SDL_GPUFilter filter)
{
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = filter;
    info.mag_filter = filter;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    return SDL_CreateGPUSampler(device, &info);
}

std::string Reason(const std::string& what)
{
    return what + ": " + SDL_GetError();
}
} // namespace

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
        return Core::Unexpected(Reason("no se pudo armar el pipeline de EASU"));
    fsr.m_rcas = CreateFullscreenPipeline(gpu, color, vertex.Value().Get(), rcas.Value().Get());
    if (fsr.m_rcas == nullptr)
        return Core::Unexpected(Reason("no se pudo armar el pipeline de RCAS"));
    fsr.m_linear = CreateClampedSampler(gpu, SDL_GPU_FILTER_LINEAR);
    fsr.m_nearest = CreateClampedSampler(gpu, SDL_GPU_FILTER_NEAREST);
    if (fsr.m_linear == nullptr || fsr.m_nearest == nullptr)
        return Core::Unexpected(Reason("no se pudieron crear los samplers de FSR"));
    return fsr;
}
} // namespace Client::Render::Gpu
