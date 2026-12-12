#include "Render/Gpu/GpuPassRecorder.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuFrameTextures.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Client::Render::Gpu
{
namespace
{
// The programs have one vertex buffer, one uniform buffer per stage and one sampler, each in the first slot
// (Shaders/*.hlsl); the skinned one reads its palettes in the first storage slot and its draw's uniforms in the second.
constexpr std::uint32_t FirstSlot = 0;
constexpr std::uint32_t SkinnedDrawSlot = 1;

// The cbuffers of Shaders/*.hlsl, byte for byte. Vulkan 1.0's uniform layout puts a float3 on 16 bytes, so no float3
// straddles a 16-byte boundary here.
struct SpriteVertexUniforms
{
    glm::mat4 projection{1.0f};
};
static_assert(sizeof(SpriteVertexUniforms) == 64);

struct SpriteFragmentUniforms
{
    std::int32_t textured = 0;
    std::int32_t alphaTest = 0;
    std::int32_t unused0 = 0;
    std::int32_t unused1 = 0;
};
static_assert(sizeof(SpriteFragmentUniforms) == 16);

struct ModelVertexUniforms
{
    glm::mat4 viewProjection{1.0f};
    glm::vec3 eyeDepthAxis{0.0f, 0.0f, 1.0f};
    float eyeDepthOffset = 0.0f;
};
static_assert(sizeof(ModelVertexUniforms) == 80);
static_assert(offsetof(ModelVertexUniforms, eyeDepthAxis) == 64);

struct ModelFragmentUniforms
{
    std::int32_t textured = 0;
    std::int32_t alphaTest = 0;
    std::int32_t textureAdd = 0;
    std::int32_t fog = 0;
    glm::vec3 fogColor{0.0f};
    float fogStart = 0.0f;
    float fogEnd = 0.0f;
    float unused0 = 0.0f;
    float unused1 = 0.0f;
    float unused2 = 0.0f;
};
static_assert(sizeof(ModelFragmentUniforms) == 48);
static_assert(offsetof(ModelFragmentUniforms, fogColor) == 16);
static_assert(offsetof(ModelFragmentUniforms, fogEnd) == 32);

std::int32_t Flag(bool value)
{
    return value ? 1 : 0;
}

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuSpriteUniforms& uniforms)
{
    const SpriteVertexUniforms vertex{.projection = uniforms.projection};
    const SpriteFragmentUniforms fragment{.textured = Flag(uniforms.textured), .alphaTest = Flag(uniforms.alphaTest)};
    SDL_PushGPUVertexUniformData(commands, FirstSlot, &vertex, sizeof(vertex));
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, &fragment, sizeof(fragment));
}

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuModelUniforms& uniforms)
{
    const ModelVertexUniforms vertex{.viewProjection = uniforms.viewProjection,
                                     .eyeDepthAxis = uniforms.eyeDepthAxis,
                                     .eyeDepthOffset = uniforms.eyeDepthOffset};
    ModelFragmentUniforms fragment{.textured = Flag(uniforms.textured),
                                   .alphaTest = Flag(uniforms.alphaTest),
                                   .textureAdd = Flag(uniforms.textureAdd)};
    if (uniforms.fog.has_value())
    {
        fragment.fog = Flag(true);
        fragment.fogColor = uniforms.fog->color;
        fragment.fogStart = uniforms.fog->start;
        fragment.fogEnd = uniforms.fog->end;
    }
    SDL_PushGPUVertexUniformData(commands, FirstSlot, &vertex, sizeof(vertex));
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, &fragment, sizeof(fragment));
}

// A skinned model's program reads the model's uniforms too, in the same slots.
bool SameUniforms(const GpuQueuedDraw& a, const GpuQueuedDraw& b)
{
    const bool sprites = a.kind == GpuDrawKind::Sprite;
    if (sprites != (b.kind == GpuDrawKind::Sprite))
        return false;
    return sprites ? a.sprite == b.sprite : a.model == b.model;
}

} // namespace

struct GpuPassRecorder::PassState
{
    SDL_GPUCommandBuffer* commands = nullptr;
    SDL_GPURenderPass* pass = nullptr;
    GpuVertexBindings vertices;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    std::optional<GpuViewport> viewport{};
    const SDL_GPUBuffer* boundVertices = nullptr;
    bool palettesBound = false;
    const GpuTexture* texture = nullptr;
    // The draw whose uniforms were pushed last.
    const GpuQueuedDraw* uniforms = nullptr;
    // The size of the textures the pass draws into: the queue's viewports are the frame's, scaled to it.
    Core::PixelSize area{};
    // The frame's size, which the queue's viewports were given for.
    Core::PixelSize frameArea{};
};

GpuPassRecorder::GpuPassRecorder(GpuPipelines& pipelines, const GpuTextureTable& textures,
                                 const GpuSkinnedMeshes& meshes, Core::Log& log)
    : m_pipelines(pipelines), m_textures(textures), m_meshes(meshes), m_log(log)
{
}

bool GpuPassRecorder::Record(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued,
                             const GpuVertexBindings& vertices, const GpuPassTarget& target, Core::PixelSize frameArea,
                             const glm::vec3& background)
{
    SDL_GPUColorTargetInfo color{};
    color.texture = target.color;
    color.clear_color = SDL_FColor{background.x, background.y, background.z, OpaqueAlpha};
    color.load_op = target.loadColor ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = target.depth;
    depth.clear_depth = FarDepth;
    depth.load_op = target.clearDepth || queued.clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth);
    if (pass == nullptr)
    {
        m_log.Error("{}", SdlFailure("empezar un render pass del frame"));
        return false;
    }
    PassState state{
        .commands = commands, .pass = pass, .vertices = vertices, .area = target.area, .frameArea = frameArea};
    for (const GpuQueuedDraw& draw : queued.draws)
    {
        RecordDraw(draw, state);
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

// A viewport without area draws nothing, as in GL; SDL GPU does not take one.
void GpuPassRecorder::RecordDraw(const GpuQueuedDraw& draw, PassState& state)
{
    if (draw.viewport.width <= 0 || draw.viewport.height <= 0)
        return;
    SDL_GPUGraphicsPipeline* pipeline = PipelineOf(draw);
    if (pipeline == nullptr)
        return;
    if (pipeline != state.pipeline)
    {
        SDL_BindGPUGraphicsPipeline(state.pass, pipeline);
        state.pipeline = pipeline;
    }
    if (state.viewport != draw.viewport)
    {
        // The render scale's scene is smaller than the frame its viewports were given for.
        const SDL_GPUViewport viewport = state.area == state.frameArea
                                             ? ViewportFromGl(draw.viewport, state.frameArea.height)
                                             : ScaledViewportFromGl(draw.viewport, state.frameArea, state.area);
        SDL_SetGPUViewport(state.pass, &viewport);
        state.viewport = draw.viewport;
    }
    if (!BindVertices(draw, state))
        return;
    const GpuTexture* texture = draw.texture != nullptr ? draw.texture.get() : m_textures.White().get();
    if (texture != state.texture)
    {
        const SDL_GPUTextureSamplerBinding binding = texture->Binding();
        SDL_BindGPUFragmentSamplers(state.pass, FirstSlot, &binding, 1);
        state.texture = texture;
    }
    PushDrawUniforms(draw, state);
    SDL_DrawGPUPrimitives(state.pass, static_cast<std::uint32_t>(draw.vertexCount), 1,
                          static_cast<std::uint32_t>(draw.firstVertex), 0);
}

bool GpuPassRecorder::BindVertices(const GpuQueuedDraw& draw, PassState& state) const
{
    SDL_GPUBufferBinding binding = draw.kind == GpuDrawKind::Sprite ? state.vertices.sprites : state.vertices.models;
    if (draw.kind == GpuDrawKind::SkinnedModel)
        binding = SDL_GPUBufferBinding{.buffer = m_meshes.Corners(draw.mesh), .offset = 0};
    if (binding.buffer == nullptr)
        return false;
    if (binding.buffer != state.boundVertices)
    {
        SDL_BindGPUVertexBuffers(state.pass, FirstSlot, &binding, 1);
        state.boundVertices = binding.buffer;
    }
    if (draw.kind == GpuDrawKind::SkinnedModel && !state.palettesBound)
    {
        SDL_BindGPUVertexStorageBuffers(state.pass, FirstSlot, &state.vertices.palettes.buffer, 1);
        state.palettesBound = true;
    }
    return true;
}

// A skinned draw's own uniforms change with every draw.
void GpuPassRecorder::PushDrawUniforms(const GpuQueuedDraw& draw, PassState& state) const
{
    if (state.uniforms == nullptr || !SameUniforms(*state.uniforms, draw))
    {
        if (draw.kind == GpuDrawKind::Sprite)
            PushUniforms(state.commands, draw.sprite);
        else
            PushUniforms(state.commands, draw.model);
        state.uniforms = &draw;
    }
    if (draw.kind == GpuDrawKind::SkinnedModel)
        SDL_PushGPUVertexUniformData(state.commands, SkinnedDrawSlot, &draw.skinned, sizeof(draw.skinned));
}

SDL_GPUGraphicsPipeline* GpuPassRecorder::PipelineOf(const GpuQueuedDraw& draw)
{
    if (draw.kind == GpuDrawKind::Sprite)
    {
        return m_pipelines.Sprite(draw.spriteBlend);
    }
    auto pipeline = draw.kind == GpuDrawKind::SkinnedModel ? m_pipelines.SkinnedModel(draw.modelPipeline)
                                                           : m_pipelines.Model(draw.modelPipeline);
    if (pipeline.HasValue())
    {
        return pipeline.Value();
    }
    const std::pair failed{draw.kind, draw.modelPipeline};
    if (std::ranges::find(m_failedModelPipelines, failed) == m_failedModelPipelines.end())
    {
        m_failedModelPipelines.push_back(failed);
        m_log.Error("{}", pipeline.Error());
    }
    return nullptr;
}
} // namespace Client::Render::Gpu
