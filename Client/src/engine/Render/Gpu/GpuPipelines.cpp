#include "Render/Gpu/GpuPipelines.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/Gpu/SdlReason.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/ModelDrawSwitches.h"
#include "Render/ModelVertex.h"
#include "Render/Skin/SkinnedCorners.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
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

// The alpha of the scene's target counts what glows: an additive draw adds its own, and what covers it takes it away.
void CountTheGlow(SDL_GPUColorTargetBlendState& state, const Blend& blend)
{
    const bool adds = blend.enabled && blend.destination == SDL_GPU_BLENDFACTOR_ONE;
    const bool covers = blend.source == SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    state.enable_blend = true;
    state.src_alpha_blendfactor = adds ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ZERO;
    if (covers)
        state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    else
        state.dst_alpha_blendfactor = blend.enabled ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ZERO;
}

// GlSpriteRenderer's SetBlendFunc; Opaque blends nothing.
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

// GlGuiRenderer's glBlendFunc: (GL_ONE, GL_ONE_MINUS_SRC_ALPHA) for the premultiplied vertex color, the 2D's for the
// others.
Blend PipelineBlendOfGuiBlend(GuiBlend blend)
{
    switch (blend)
    {
    case GuiBlend::Premultiplied:
        return {true, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA};
    case GuiBlend::Alpha:
    case GuiBlend::AlphaNoTest:
        return SpriteBlend(BlendMode::Alpha);
    case GuiBlend::Opaque:
        return SpriteBlend(BlendMode::Opaque);
    case GuiBlend::Additive:
        return SpriteBlend(BlendMode::Additive);
    }
    return {};
}

std::string_view GuiBlendName(GuiBlend blend)
{
    switch (blend)
    {
    case GuiBlend::Premultiplied:
        return "Premultiplied";
    case GuiBlend::Alpha:
        return "Alpha";
    case GuiBlend::AlphaNoTest:
        return "AlphaNoTest";
    case GuiBlend::Opaque:
        return "Opaque";
    case GuiBlend::Additive:
        return "Additive";
    }
    return "unknown";
}

std::string_view SpriteBlendName(BlendMode blend)
{
    switch (blend)
    {
    case BlendMode::Alpha:
        return "Alpha";
    case BlendMode::Additive:
        return "Additive";
    case BlendMode::Opaque:
        break;
    }
    return "Opaque";
}

// GlModelRenderer's SetBlend: Opaque and Shadow blend nothing.
Blend ModelBlendOf(ModelBlend blend)
{
    switch (blend)
    {
    case ModelBlend::Opaque:
    case ModelBlend::Shadow:
        break;
    case ModelBlend::Subtractive:
        return {true, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR};
    case ModelBlend::Multiplicative:
        return {true, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_SRC_COLOR};
    case ModelBlend::Additive:
        return {true, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE};
    case ModelBlend::InverseColorAdditive:
        return {true, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_GPU_BLENDFACTOR_ONE};
    case ModelBlend::Alpha:
    case ModelBlend::BlendedShadow:
        return {true, SDL_GPU_BLENDFACTOR_SRC_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA};
    }
    return {};
}

std::string_view ModelBlendName(ModelBlend blend)
{
    switch (blend)
    {
    case ModelBlend::Opaque:
        return "Opaque";
    case ModelBlend::Alpha:
        return "Alpha";
    case ModelBlend::Additive:
        return "Additive";
    case ModelBlend::Shadow:
        return "Shadow";
    case ModelBlend::BlendedShadow:
        return "BlendedShadow";
    case ModelBlend::Subtractive:
        return "Subtractive";
    case ModelBlend::InverseColorAdditive:
        return "InverseColorAdditive";
    case ModelBlend::Multiplicative:
        return "Multiplicative";
    }
    return "unknown";
}

// The three attributes both vertex types have, at the locations the HLSL reads: position, uv, color.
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

// GlGuiRenderer's attributes: the pixel position, the four color floats and the uv.
VertexLayout GuiLayout()
{
    static_assert(sizeof(GuiVertex) == 32);
    return VertexLayout{.pitch = sizeof(GuiVertex),
                        .attributes = {{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(GuiVertex, position)},
                                        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GuiVertex, color)},
                                        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(GuiVertex, uv)}}}};
}

VertexLayout ModelLayout()
{
    static_assert(sizeof(ModelVertex) == 9 * sizeof(float));
    return VertexLayout{.pitch = sizeof(ModelVertex),
                        .attributes = {{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(ModelVertex, position)},
                                        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(ModelVertex, uv)},
                                        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(ModelVertex, color)}}}};
}

// SkinnedModel.vert.hlsl's inputs: the rest position with its bone, the rest normal with its bone, and the uv.
VertexLayout SkinnedLayout()
{
    static_assert(offsetof(SkinnedCorner, positionBone) == offsetof(SkinnedCorner, position) + sizeof(glm::vec3));
    static_assert(offsetof(SkinnedCorner, normalBone) == offsetof(SkinnedCorner, normal) + sizeof(glm::vec3));
    return VertexLayout{.pitch = sizeof(SkinnedCorner),
                        .attributes = {{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(SkinnedCorner, position)},
                                        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(SkinnedCorner, normal)},
                                        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(SkinnedCorner, uv)}}}};
}

// How much further from the sun a slanted face goes in its shadow map.
constexpr float SunDepthSlope = 1.5f;

struct PipelineShape
{
    SDL_GPUShader* vertex = nullptr;
    SDL_GPUShader* fragment = nullptr;
    VertexLayout layout;
    Blend blend;
    bool cull = false;
    bool depthTest = false;
    bool depthWrite = false;
};

// Every pipeline declares the frame's depth format: the sprites draw in the model's render pass, so they have the same
// depth attachment and just do not use it. `make` makes it from the description.
SDL_GPUGraphicsPipeline* CreatePipeline(const GpuPipelineMaker& make, SDL_GPUDevice* device,
                                        SDL_GPUTextureFormat colorFormat, SDL_GPUTextureFormat depthFormat,
                                        const GpuPipelineLook& look, const PipelineShape& shape)
{
    const bool sun = look.use == GpuPipelineUse::SunDepth;
    const bool depthAlone = sun || look.use == GpuPipelineUse::Depth;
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
    color.blend_state.color_write_mask =
        SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B | SDL_GPU_COLORCOMPONENT_A;
    if (look.use == GpuPipelineUse::Scene)
        CountTheGlow(color.blend_state, shape.blend);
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
    info.rasterizer_state.cull_mode = shape.cull && !sun ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    info.rasterizer_state.enable_depth_bias = sun;
    info.rasterizer_state.depth_bias_slope_factor = sun ? SunDepthSlope : 0.0f;
    info.multisample_state.sample_count = look.samples;
    // GL writes no depth while its test is off.
    info.depth_stencil_state.enable_depth_test = shape.depthTest;
    info.depth_stencil_state.enable_depth_write = shape.depthTest && shape.depthWrite;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    info.target_info.color_target_descriptions = &color;
    info.target_info.num_color_targets = depthAlone ? 0 : 1;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = depthFormat;
    return make(device, &info);
}

GpuProgram ModelFragmentOf(GpuPipelineUse use)
{
    switch (use)
    {
    case GpuPipelineUse::Frame:
        break;
    case GpuPipelineUse::Scene:
        return GpuProgram::SceneModelFragment;
    case GpuPipelineUse::Depth:
    case GpuPipelineUse::SunDepth:
        return GpuProgram::SolidDepthFragment;
    }
    return GpuProgram::ModelFragment;
}

std::string ModelPipelineFailure(const ModelPipelineKey& key, bool skinned)
{
    return SdlReason(std::string("no se pudo armar el pipeline del 3D") + (skinned ? " animado" : "") + " (mezcla " +
                     std::string(ModelBlendName(key.blend)) + ", culling " + (key.cull ? "sí" : "no") +
                     ", prueba de profundidad " + (key.depthTest ? "sí" : "no") + ", escritura de profundidad " +
                     (key.depthWrite ? "sí" : "no") + ")");
}
} // namespace

ModelPipelineKey PipelineKeyOf(const ModelDrawCommand& command)
{
    const ModelDrawSwitches switches = SwitchesOf(command);
    return ModelPipelineKey{.blend = command.state.blend,
                            .cull = switches.cull,
                            .depthTest = switches.depthTest,
                            .depthWrite = switches.depthWrite};
}

GpuPipelines::GpuPipelines(SDL_GPUDevice* device, SDL_GPUTextureFormat color, SDL_GPUTextureFormat depth,
                           GpuShader spriteVertex, GpuShader spriteFragment, GpuShader guiVertex, GpuShader guiFragment,
                           GpuShader modelVertex, GpuShader modelFragment,
                           Core::Expected<GpuShader, std::string> skinnedModelVertex,
                           GpuPipelineMaker makeSkinnedPipeline, GpuPipelineLook look)
    : m_device(device), m_color(color), m_depth(depth), m_spriteVertex(std::move(spriteVertex)),
      m_spriteFragment(std::move(spriteFragment)), m_guiVertex(std::move(guiVertex)),
      m_guiFragment(std::move(guiFragment)), m_modelVertex(std::move(modelVertex)),
      m_modelFragment(std::move(modelFragment)), m_skinnedModelVertex(std::move(skinnedModelVertex)),
      m_makeSkinnedPipeline(std::move(makeSkinnedPipeline)), m_look(look)
{
}

GpuPipelines::GpuPipelines(GpuPipelines&& other) noexcept
    : m_device(other.m_device), m_color(other.m_color), m_depth(other.m_depth),
      m_spriteVertex(std::move(other.m_spriteVertex)), m_spriteFragment(std::move(other.m_spriteFragment)),
      m_guiVertex(std::move(other.m_guiVertex)), m_guiFragment(std::move(other.m_guiFragment)),
      m_modelVertex(std::move(other.m_modelVertex)), m_modelFragment(std::move(other.m_modelFragment)),
      m_skinnedModelVertex(std::move(other.m_skinnedModelVertex)),
      m_makeSkinnedPipeline(std::move(other.m_makeSkinnedPipeline)), m_look(other.m_look),
      m_sprites(std::exchange(other.m_sprites, {})), m_guis(std::exchange(other.m_guis, {})),
      m_models(std::exchange(other.m_models, {})), m_skinnedModels(std::exchange(other.m_skinnedModels, {}))
{
}

GpuPipelines::~GpuPipelines()
{
    ReleasePipelines();
}

void GpuPipelines::ReleasePipelines()
{
    for (SDL_GPUGraphicsPipeline* pipeline : m_sprites)
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
    for (SDL_GPUGraphicsPipeline* pipeline : m_guis)
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
    for (SDL_GPUGraphicsPipeline* pipeline : m_models)
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
    for (SDL_GPUGraphicsPipeline* pipeline : m_skinnedModels)
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
}

Core::Expected<GpuPipelines, std::string> GpuPipelines::Create(const GpuDevice& device, SDL_GPUTextureFormat color,
                                                               SDL_GPUTextureFormat depth, GpuSkinnedMakers skinned,
                                                               GpuPipelineLook look)
{
    std::array<Core::Expected<GpuShader, std::string>, 6> shaders{
        CreateGpuShader(device, GpuProgram::SpriteVertex), CreateGpuShader(device, GpuProgram::SpriteFragment),
        CreateGpuShader(device, GpuProgram::GuiVertex),    CreateGpuShader(device, GpuProgram::GuiFragment),
        CreateGpuShader(device, GpuProgram::ModelVertex),  CreateGpuShader(device, ModelFragmentOf(look.use))};
    for (const Core::Expected<GpuShader, std::string>& shader : shaders)
        if (!shader.HasValue())
            return Core::Unexpected(shader.Error());
    GpuPipelines pipelines(device.Device(), color, depth, std::move(shaders[0]).Value(), std::move(shaders[1]).Value(),
                           std::move(shaders[2]).Value(), std::move(shaders[3]).Value(), std::move(shaders[4]).Value(),
                           std::move(shaders[5]).Value(), skinned.shader(device, GpuProgram::SkinnedModelVertex),
                           std::move(skinned.pipeline), look);
    // The depth alone has no 2D.
    if (look.use == GpuPipelineUse::Depth || look.use == GpuPipelineUse::SunDepth)
        return pipelines;
    for (const BlendMode blend : {BlendMode::Alpha, BlendMode::Additive, BlendMode::Opaque})
    {
        const PipelineShape shape{.vertex = pipelines.m_spriteVertex.Get(),
                                  .fragment = pipelines.m_spriteFragment.Get(),
                                  .layout = SpriteLayout(),
                                  .blend = SpriteBlend(blend)};
        SDL_GPUGraphicsPipeline*& pipeline = pipelines.m_sprites[static_cast<std::size_t>(blend)];
        pipeline = CreatePipeline(SDL_CreateGPUGraphicsPipeline, device.Device(), color, depth, look, shape);
        if (pipeline == nullptr)
            return Core::Unexpected(
                SdlReason("no se pudo armar el pipeline del 2D (mezcla " + std::string(SpriteBlendName(blend)) + ")"));
    }
    if (Core::Expected<void, std::string> gui = pipelines.CreateGuiPipelines(device); !gui.HasValue())
        return Core::Unexpected(gui.Error());
    return pipelines;
}

Core::Expected<void, std::string> GpuPipelines::CreateGuiPipelines(const GpuDevice& device)
{
    for (std::size_t index = 0; index < GuiBlendCount; ++index)
    {
        const auto blend = static_cast<GuiBlend>(index);
        const PipelineShape shape{.vertex = m_guiVertex.Get(),
                                  .fragment = m_guiFragment.Get(),
                                  .layout = GuiLayout(),
                                  .blend = PipelineBlendOfGuiBlend(blend)};
        m_guis[index] = CreatePipeline(SDL_CreateGPUGraphicsPipeline, device.Device(), m_color, m_depth, m_look, shape);
        if (m_guis[index] == nullptr)
            return Core::Unexpected(
                SdlReason("no se pudo armar el pipeline del GUI (mezcla " + std::string(GuiBlendName(blend)) + ")"));
    }
    return {};
}

SDL_GPUGraphicsPipeline* GpuPipelines::Gui(GuiBlend blend) const
{
    return m_guis[static_cast<std::size_t>(blend)];
}

SDL_GPUGraphicsPipeline* GpuPipelines::Sprite(BlendMode blend) const
{
    return m_sprites[static_cast<std::size_t>(blend)];
}

Core::Expected<SDL_GPUGraphicsPipeline*, std::string> GpuPipelines::Model(const ModelPipelineKey& key)
{
    return ModelPipeline(key, false);
}

Core::Expected<SDL_GPUGraphicsPipeline*, std::string> GpuPipelines::SkinnedModel(const ModelPipelineKey& key)
{
    return ModelPipeline(key, true);
}

bool GpuPipelines::CanSkin() const
{
    return m_skinnedModelVertex.HasValue();
}

const std::string& GpuPipelines::SkinnedShaderError() const
{
    return m_skinnedModelVertex.Error();
}

Core::Expected<SDL_GPUGraphicsPipeline*, std::string> GpuPipelines::ModelPipeline(const ModelPipelineKey& key,
                                                                                  bool skinned)
{
    if (skinned && !CanSkin())
        return Core::Unexpected(SkinnedShaderError());
    const std::size_t flags = (key.cull ? 4U : 0U) + (key.depthTest ? 2U : 0U) + (key.depthWrite ? 1U : 0U);
    std::array<SDL_GPUGraphicsPipeline*, ModelPipelineCount>& cache = skinned ? m_skinnedModels : m_models;
    SDL_GPUGraphicsPipeline*& pipeline = cache[static_cast<std::size_t>(key.blend) * ModelFlagCombinations + flags];
    if (pipeline == nullptr)
    {
        const PipelineShape shape{.vertex = skinned ? m_skinnedModelVertex.Value().Get() : m_modelVertex.Get(),
                                  .fragment = m_modelFragment.Get(),
                                  .layout = skinned ? SkinnedLayout() : ModelLayout(),
                                  .blend = ModelBlendOf(key.blend),
                                  .cull = key.cull,
                                  .depthTest = key.depthTest,
                                  .depthWrite = key.depthWrite};
        pipeline = skinned ? CreatePipeline(m_makeSkinnedPipeline, m_device, m_color, m_depth, m_look, shape)
                           : CreatePipeline(SDL_CreateGPUGraphicsPipeline, m_device, m_color, m_depth, m_look, shape);
        if (pipeline == nullptr)
            return Core::Unexpected(ModelPipelineFailure(key, skinned));
    }
    return pipeline;
}

std::size_t GpuPipelines::ModelPipelinesBuilt() const
{
    return static_cast<std::size_t>(
        std::ranges::count_if(m_models, [](const SDL_GPUGraphicsPipeline* pipeline) { return pipeline != nullptr; }));
}
} // namespace Client::Render::Gpu
