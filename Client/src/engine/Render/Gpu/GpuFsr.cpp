#include "Render/Gpu/GpuFsr.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/FsrConstants.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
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

// The fragment shader's one uniform block and one texture, in the first slots (Shaders/FsrEasu.frag.hlsl and
// FsrRcas.frag.hlsl).
constexpr std::uint32_t FirstSlot = 0;
constexpr std::uint32_t TriangleVertices = 3;

struct FullscreenPass
{
    std::string_view name;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    std::span<const std::uint32_t> constants;
};

// One triangle over the whole target, which every pixel of it covers: what it held before does not matter.
Core::Expected<void, std::string> DrawFullscreen(SDL_GPUCommandBuffer* commands, const FullscreenPass& pass,
                                                 SDL_GPUTexture* source, SDL_GPUTexture* target)
{
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, pass.constants.data(),
                                   static_cast<std::uint32_t>(pass.constants.size_bytes()));
    SDL_GPUColorTargetInfo color{};
    color.texture = target;
    color.load_op = SDL_GPU_LOADOP_DONT_CARE;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* render = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
    if (render == nullptr)
        return Core::Unexpected(Reason("no se pudo empezar el render pass de " + std::string(pass.name)));
    SDL_BindGPUGraphicsPipeline(render, pass.pipeline);
    const SDL_GPUTextureSamplerBinding binding{.texture = source, .sampler = pass.sampler};
    SDL_BindGPUFragmentSamplers(render, FirstSlot, &binding, 1);
    SDL_DrawGPUPrimitives(render, TriangleVertices, 1, 0, 0);
    SDL_EndGPURenderPass(render);
    return {};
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

Core::Expected<void, std::string> GpuFsr::Upscale(SDL_GPUCommandBuffer* commands, GpuFsrImage source,
                                                  GpuFsrImage target) const
{
    const std::array<std::uint32_t, 16> constants = EasuConstants(source.size, target.size);
    return DrawFullscreen(commands, FullscreenPass{"EASU", m_easu, m_linear, constants}, source.texture,
                          target.texture);
}

Core::Expected<void, std::string> GpuFsr::Sharpen(SDL_GPUCommandBuffer* commands, GpuFsrImage source,
                                                  GpuFsrImage target, float stops) const
{
    const std::array<std::uint32_t, 4> constants = RcasConstants(stops);
    return DrawFullscreen(commands, FullscreenPass{"RCAS", m_rcas, m_nearest, constants}, source.texture,
                          target.texture);
}
} // namespace Client::Render::Gpu
