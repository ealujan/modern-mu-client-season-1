#include "Render/Gpu/GpuPipelines.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaderBlobs.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace Client::Render::Gpu
{
namespace
{
struct Blend
{
    bool enabled = false;
    SDL_GPUBlendFactor source = SDL_GPU_BLENDFACTOR_ONE;
    SDL_GPUBlendFactor destination = SDL_GPU_BLENDFACTOR_ZERO;
};

// glBlendFunc's factors weigh alpha too, where a _COLOR factor reads the alpha; Direct3D 12 refuses _COLOR factors for
// alpha, so they go as their _ALPHA twins, which weigh alpha the same.
SDL_GPUBlendFactor AlphaFactor(SDL_GPUBlendFactor factor)
{
    switch (factor)
    {
    case SDL_GPU_BLENDFACTOR_SRC_COLOR:
        return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR:
        return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    default:
        return factor;
    }
}

// GlSpriteRenderer's SetBlendFunc.
Blend SpriteBlend(BlendMode blend)
{
    switch (blend)
    {
    case BlendMode::Alpha:
        return {true, SDL_GPU_BLENDFACTOR_SRC_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA};
    case BlendMode::Additive:
        return {true, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE};
    case BlendMode::Opaque:
        break;
    }
    return {};
}

// GlModelRenderer's SetBlend, by the kind ModelBlendKind gives.
std::size_t ModelBlendKind(ModelBlend blend)
{
    switch (blend)
    {
    case ModelBlend::Opaque:
    case ModelBlend::Shadow:
        return 0;
    case ModelBlend::Subtractive:
        return 1;
    case ModelBlend::Multiplicative:
        return 2;
    case ModelBlend::Additive:
        return 3;
    case ModelBlend::InverseColorAdditive:
        return 4;
    case ModelBlend::Alpha:
    case ModelBlend::BlendedShadow:
        return 5;
    }
    return 0;
}

Blend ModelBlendOfKind(std::size_t kind)
{
    switch (kind)
    {
    case 1:
        return {true, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR};
    case 2:
        return {true, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_SRC_COLOR};
    case 3:
        return {true, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE};
    case 4:
        return {true, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_GPU_BLENDFACTOR_ONE};
    case 5:
        return {true, SDL_GPU_BLENDFACTOR_SRC_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA};
    default:
        return {};
    }
}

SDL_GPUShader* CreateShader(SDL_GPUDevice* device, SDL_GPUShaderFormat format, std::span<const std::uint8_t> spirv,
                            std::span<const std::uint8_t> dxil, SDL_GPUShaderStage stage)
{
    const std::span<const std::uint8_t> code = format == SDL_GPU_SHADERFORMAT_SPIRV ? spirv : dxil;
    SDL_GPUShaderCreateInfo info{};
    info.code_size = code.size();
    info.code = code.data();
    info.entrypoint = "main";
    info.format = format;
    info.stage = stage;
    info.num_samplers = stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? 1 : 0;
    info.num_uniform_buffers = 1;
    return SDL_CreateGPUShader(device, &info);
}

struct VertexLayout
{
    std::uint32_t pitch = 0;
    std::array<SDL_GPUVertexAttribute, 3> attributes{};
};

VertexLayout SpriteLayout()
{
    static_assert(sizeof(SpriteVertex) == 8 * sizeof(float));
    return VertexLayout{.pitch = sizeof(SpriteVertex),
                        .attributes = {{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(SpriteVertex, x)},
                                        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(SpriteVertex, u)},
                                        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(SpriteVertex, color)}}}};
}

VertexLayout ModelLayout()
{
    static_assert(sizeof(ModelVertex) == 9 * sizeof(float));
    return VertexLayout{.pitch = sizeof(ModelVertex),
                        .attributes = {{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(ModelVertex, position)},
                                        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(ModelVertex, uv)},
                                        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(ModelVertex, color)}}}};
}

struct PipelineShape
{
    SDL_GPUShader* vertex = nullptr;
    SDL_GPUShader* fragment = nullptr;
    VertexLayout layout;
    Blend blend;
    bool cull = false;
    // Without depth, the pipeline draws in a render pass that has no depth target (the 2D's).
    bool hasDepth = false;
    bool depthTest = false;
    bool depthWrite = false;
};

SDL_GPUGraphicsPipeline* CreatePipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat colorFormat,
                                        SDL_GPUTextureFormat depthFormat, const PipelineShape& shape)
{
    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0;
    buffer.pitch = shape.layout.pitch;
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUColorTargetDescription color{};
    color.format = colorFormat;
    color.blend_state.enable_blend = shape.blend.enabled;
    color.blend_state.src_color_blendfactor = shape.blend.source;
    color.blend_state.dst_color_blendfactor = shape.blend.destination;
    color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color.blend_state.src_alpha_blendfactor = AlphaFactor(shape.blend.source);
    color.blend_state.dst_alpha_blendfactor = AlphaFactor(shape.blend.destination);
    color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = shape.vertex;
    info.fragment_shader = shape.fragment;
    info.vertex_input_state.vertex_buffer_descriptions = &buffer;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = shape.layout.attributes.data();
    info.vertex_input_state.num_vertex_attributes = static_cast<std::uint32_t>(shape.layout.attributes.size());
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // GL's GL_BACK and GL_CCW, which the client never changes (GlModelRenderer.h).
    info.rasterizer_state.cull_mode = shape.cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    // GL writes no depth while its test is off.
    info.depth_stencil_state.enable_depth_test = shape.depthTest;
    info.depth_stencil_state.enable_depth_write = shape.depthTest && shape.depthWrite;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    info.target_info.color_target_descriptions = &color;
    info.target_info.num_color_targets = 1;
    info.target_info.has_depth_stencil_target = shape.hasDepth;
    info.target_info.depth_stencil_format = shape.hasDepth ? depthFormat : SDL_GPU_TEXTUREFORMAT_INVALID;
    return SDL_CreateGPUGraphicsPipeline(device, &info);
}

std::string SdlError(const char* what)
{
    return std::string(what) + ": " + SDL_GetError();
}
} // namespace

GpuPipelines::GpuPipelines(SDL_GPUDevice* device, SDL_GPUTextureFormat colorFormat, SDL_GPUTextureFormat depthFormat)
    : m_device(device), m_colorFormat(colorFormat), m_depthFormat(depthFormat)
{
}

GpuPipelines::GpuPipelines(GpuPipelines&& other) noexcept
    : m_device(other.m_device), m_colorFormat(other.m_colorFormat), m_depthFormat(other.m_depthFormat),
      m_spriteVertex(std::exchange(other.m_spriteVertex, nullptr)),
      m_spriteFragment(std::exchange(other.m_spriteFragment, nullptr)),
      m_modelVertex(std::exchange(other.m_modelVertex, nullptr)),
      m_modelFragment(std::exchange(other.m_modelFragment, nullptr)), m_sprites(std::exchange(other.m_sprites, {})),
      m_models(std::exchange(other.m_models, {}))
{
}

GpuPipelines::~GpuPipelines()
{
    for (SDL_GPUGraphicsPipeline* pipeline : m_sprites)
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
    for (SDL_GPUGraphicsPipeline* pipeline : m_models)
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
    for (SDL_GPUShader* shader : {m_spriteVertex, m_spriteFragment, m_modelVertex, m_modelFragment})
        if (shader != nullptr)
            SDL_ReleaseGPUShader(m_device, shader);
}

Core::Expected<GpuPipelines, std::string>
GpuPipelines::Create(const GpuDevice& device, SDL_GPUTextureFormat colorFormat, SDL_GPUTextureFormat depthFormat)
{
    namespace Blobs = ShaderBlobs;
    SDL_GPUDevice* gpu = device.Device();
    const SDL_GPUShaderFormat format = device.ShaderFormat();
    GpuPipelines pipelines(gpu, colorFormat, depthFormat);
    pipelines.m_spriteVertex =
        CreateShader(gpu, format, Blobs::SpriteVertexSpirv, Blobs::SpriteVertexDxil, SDL_GPU_SHADERSTAGE_VERTEX);
    pipelines.m_spriteFragment =
        CreateShader(gpu, format, Blobs::SpriteFragmentSpirv, Blobs::SpriteFragmentDxil, SDL_GPU_SHADERSTAGE_FRAGMENT);
    pipelines.m_modelVertex =
        CreateShader(gpu, format, Blobs::ModelVertexSpirv, Blobs::ModelVertexDxil, SDL_GPU_SHADERSTAGE_VERTEX);
    pipelines.m_modelFragment =
        CreateShader(gpu, format, Blobs::ModelFragmentSpirv, Blobs::ModelFragmentDxil, SDL_GPU_SHADERSTAGE_FRAGMENT);
    if (pipelines.m_spriteVertex == nullptr || pipelines.m_spriteFragment == nullptr ||
        pipelines.m_modelVertex == nullptr || pipelines.m_modelFragment == nullptr)
        return Core::Unexpected(SdlError("SDL GPU no tomó un shader"));
    for (const BlendMode blend : {BlendMode::Alpha, BlendMode::Additive, BlendMode::Opaque})
    {
        const PipelineShape shape{.vertex = pipelines.m_spriteVertex,
                                  .fragment = pipelines.m_spriteFragment,
                                  .layout = SpriteLayout(),
                                  .blend = SpriteBlend(blend)};
        SDL_GPUGraphicsPipeline*& pipeline = pipelines.m_sprites[static_cast<std::size_t>(blend)];
        pipeline = CreatePipeline(gpu, colorFormat, depthFormat, shape);
        if (pipeline == nullptr)
            return Core::Unexpected(SdlError("SDL GPU no armó el pipeline del 2D"));
    }
    return pipelines;
}

SDL_GPUGraphicsPipeline* GpuPipelines::Sprite(BlendMode blend) const
{
    return m_sprites[static_cast<std::size_t>(blend)];
}

SDL_GPUGraphicsPipeline* GpuPipelines::Model(const ModelPipelineKey& key)
{
    const std::size_t kind = ModelBlendKind(key.blend);
    const std::size_t index = kind * 8 + (key.cull ? 4U : 0U) + (key.depthTest ? 2U : 0U) + (key.depthWrite ? 1U : 0U);
    if (m_models[index] == nullptr)
    {
        const PipelineShape shape{.vertex = m_modelVertex,
                                  .fragment = m_modelFragment,
                                  .layout = ModelLayout(),
                                  .blend = ModelBlendOfKind(kind),
                                  .cull = key.cull,
                                  .hasDepth = true,
                                  .depthTest = key.depthTest,
                                  .depthWrite = key.depthWrite};
        m_models[index] = CreatePipeline(m_device, m_colorFormat, m_depthFormat, shape);
    }
    return m_models[index];
}

std::size_t GpuPipelines::ModelPipelinesBuilt() const
{
    return static_cast<std::size_t>(
        std::ranges::count_if(m_models, [](const SDL_GPUGraphicsPipeline* pipeline) { return pipeline != nullptr; }));
}
} // namespace Client::Render::Gpu
