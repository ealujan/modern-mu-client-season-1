#include "Render/Gpu/GpuFullscreen.h"

#include "Core/Expected.h"
#include "Render/Gpu/SdlReason.h"

#include <SDL3/SDL_gpu.h>

#include <cstdint>
#include <string>

namespace Client::Render::Gpu
{
namespace
{
constexpr std::uint32_t FirstSlot = 0;
constexpr std::uint32_t TriangleVertices = 3;
} // namespace

// No vertex buffer: Shaders/Fullscreen.vert.hlsl makes the triangle from the vertex numbers.
SDL_GPUGraphicsPipeline* CreateFullscreenPipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                                                  SDL_GPUShader* vertex, SDL_GPUShader* fragment, FullscreenBlend blend)
{
    SDL_GPUColorTargetDescription color{};
    color.format = format;
    color.blend_state.enable_blend = blend == FullscreenBlend::Add;
    color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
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

// One triangle over the whole target, which every pixel of it covers.
Core::Expected<void, std::string> DrawFullscreen(SDL_GPUCommandBuffer* commands, const FullscreenPass& pass,
                                                 SDL_GPUTexture* target)
{
    if (!pass.constants.empty())
        SDL_PushGPUFragmentUniformData(commands, FirstSlot, pass.constants.data(),
                                       static_cast<std::uint32_t>(pass.constants.size()));
    SDL_GPUColorTargetInfo color{};
    color.texture = target;
    color.load_op = pass.blend == FullscreenBlend::Add ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* render = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
    if (render == nullptr)
        return Core::Unexpected(SdlReason("no se pudo empezar el render pass de " + std::string(pass.name)));
    SDL_BindGPUGraphicsPipeline(render, pass.pipeline);
    SDL_BindGPUFragmentSamplers(render, FirstSlot, pass.images.data(), static_cast<std::uint32_t>(pass.images.size()));
    SDL_DrawGPUPrimitives(render, TriangleVertices, 1, 0, 0);
    SDL_EndGPURenderPass(render);
    return {};
}
} // namespace Client::Render::Gpu
