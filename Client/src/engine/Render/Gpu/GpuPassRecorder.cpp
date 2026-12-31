#include "Render/Gpu/GpuPassRecorder.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuFrameTextures.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_rect.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cmath>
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
// SceneModel.frag.hlsl's block of the scene.
constexpr std::uint32_t SceneSlot = 1;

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

struct GuiVertexUniforms
{
    glm::vec2 screen{1.0f};
    glm::vec2 translation{0.0f};
    glm::mat4 projection{1.0f};
    std::int32_t spriteSpace = 0;
    std::int32_t unused0 = 0;
    std::int32_t unused1 = 0;
    std::int32_t unused2 = 0;
};
static_assert(sizeof(GuiVertexUniforms) == 96);
static_assert(offsetof(GuiVertexUniforms, projection) == 16);
static_assert(offsetof(GuiVertexUniforms, spriteSpace) == 80);

struct GuiFragmentUniforms
{
    std::int32_t textured = 0;
    float alphaReference = 0.0f;
    std::int32_t unused0 = 0;
    std::int32_t unused1 = 0;
};
static_assert(sizeof(GuiFragmentUniforms) == 16);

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
    std::int32_t surface = 0;
    float unused1 = 0.0f;
    float unused2 = 0.0f;
};
static_assert(sizeof(ModelFragmentUniforms) == 48);
static_assert(offsetof(ModelFragmentUniforms, fogColor) == 16);
static_assert(offsetof(ModelFragmentUniforms, fogEnd) == 32);

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuSpriteUniforms& uniforms)
{
    const SpriteVertexUniforms vertex{.projection = uniforms.projection};
    const SpriteFragmentUniforms fragment{.textured = Flag(uniforms.textured), .alphaTest = Flag(uniforms.alphaTest)};
    SDL_PushGPUVertexUniformData(commands, FirstSlot, &vertex, sizeof(vertex));
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, &fragment, sizeof(fragment));
}

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuGuiUniforms& uniforms)
{
    const GuiVertexUniforms vertex{.screen = uniforms.screen,
                                   .translation = uniforms.translation,
                                   .projection = uniforms.projection,
                                   .spriteSpace = Flag(uniforms.spriteSpace)};
    const GuiFragmentUniforms fragment{.textured = Flag(uniforms.textured), .alphaReference = uniforms.alphaReference};
    SDL_PushGPUVertexUniformData(commands, FirstSlot, &vertex, sizeof(vertex));
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, &fragment, sizeof(fragment));
}

// SceneModel.frag.hlsl's: what the effects do to a draw.
enum class Surface : std::int32_t
{
    Plain = 0,
    // Takes shadow, light and contact.
    Solid = 1,
    // Adds its light: it glows, and fades where it meets a solid.
    Shine = 2,
    // Smoke and the like: it fades there too.
    Veil = 3,
};

bool WritesTheWorld(const GpuQueuedDraw& draw)
{
    const bool model = draw.kind == GpuDrawKind::Model || draw.kind == GpuDrawKind::SkinnedModel;
    const bool solid = draw.modelPipeline.blend == ModelBlend::Opaque || draw.modelPipeline.blend == ModelBlend::Alpha;
    return model && solid && draw.model.world && draw.modelPipeline.depthTest && draw.modelPipeline.depthWrite;
}

bool IsFlatShadow(const GpuQueuedDraw& draw)
{
    return draw.kind == GpuDrawKind::SkinnedModel && draw.skinned.flattened != 0;
}

Surface SurfaceOf(const GpuQueuedDraw& draw)
{
    if (IsFlatShadow(draw))
        return Surface::Plain;
    // The ground's second layer blends over the first without writing depth again.
    if (WritesTheWorld(draw) || (draw.model.world && draw.kind == GpuDrawKind::Model &&
                                 draw.modelPipeline.blend == ModelBlend::Alpha && !draw.model.alphaTest))
        return Surface::Solid;
    switch (draw.modelPipeline.blend)
    {
    case ModelBlend::Additive:
    case ModelBlend::InverseColorAdditive:
        return Surface::Shine;
    case ModelBlend::Alpha:
        return Surface::Veil;
    default:
        return Surface::Plain;
    }
}

bool Records(GpuPassDraws draws, const GpuQueuedDraw& draw)
{
    switch (draws)
    {
    case GpuPassDraws::All:
        return true;
    case GpuPassDraws::WithoutFlatShadows:
        return !IsFlatShadow(draw);
    case GpuPassDraws::Solids:
        return WritesTheWorld(draw) && !IsFlatShadow(draw);
    case GpuPassDraws::Casters:
        return WritesTheWorld(draw) && !IsFlatShadow(draw) && draw.throwsShadow;
    }
    return true;
}

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuModelUniforms& uniforms, Surface surface,
                  const std::optional<glm::mat4>& viewProjection)
{
    const ModelVertexUniforms vertex{.viewProjection = viewProjection.value_or(uniforms.viewProjection),
                                     .eyeDepthAxis = uniforms.eyeDepthAxis,
                                     .eyeDepthOffset = uniforms.eyeDepthOffset};
    ModelFragmentUniforms fragment{.textured = Flag(uniforms.textured),
                                   .alphaTest = Flag(uniforms.alphaTest),
                                   .textureAdd = Flag(uniforms.textureAdd),
                                   .surface = static_cast<std::int32_t>(surface)};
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

// A skinned model's program reads the model's uniforms too, in the same slots. A GUI draw's are its own, and change
// with each command.
bool SameUniforms(const GpuQueuedDraw& a, const GpuQueuedDraw& b)
{
    if (a.kind == GpuDrawKind::Gui || b.kind == GpuDrawKind::Gui)
        return false;
    const bool sprites = a.kind == GpuDrawKind::Sprite;
    if (sprites != (b.kind == GpuDrawKind::Sprite))
        return false;
    return sprites ? a.sprite == b.sprite : a.model == b.model && SurfaceOf(a) == SurfaceOf(b);
}

// The scissor of a GUI draw on a target of `area`, for queue coordinates given for a `frameArea` frame, cut to the
// target: the render scale's scene is smaller than the frame its draws were queued for. A scaled side goes to the first
// pixel whose center is past it, as the card cuts at a viewport with a fraction of a pixel; a side that touches a
// border of the frame touches the same border of the target. Empty when nothing of it is on the target.
GuiScissor TargetScissor(const GuiScissor& scissor, Core::PixelSize frameArea, Core::PixelSize area)
{
    const bool scaled = area != frameArea && frameArea.width > 0 && frameArea.height > 0;
    const auto scale = [](std::int32_t value, int to, int from)
    { return static_cast<std::int32_t>(std::ceil(static_cast<double>(value) * to / from - 0.5)); };
    std::int64_t left = scissor.x;
    std::int64_t top = scissor.y;
    std::int64_t right = static_cast<std::int64_t>(scissor.x) + scissor.width;
    std::int64_t bottom = static_cast<std::int64_t>(scissor.y) + scissor.height;
    if (scaled)
    {
        left = scale(scissor.x, area.width, frameArea.width);
        top = scale(scissor.y, area.height, frameArea.height);
        right = scale(static_cast<std::int32_t>(right), area.width, frameArea.width);
        bottom = scale(static_cast<std::int32_t>(bottom), area.height, frameArea.height);
    }
    left = std::clamp<std::int64_t>(left, 0, area.width);
    top = std::clamp<std::int64_t>(top, 0, area.height);
    right = std::clamp<std::int64_t>(right, left, area.width);
    bottom = std::clamp<std::int64_t>(bottom, top, area.height);
    return GuiScissor{.x = static_cast<std::int32_t>(left),
                      .y = static_cast<std::int32_t>(top),
                      .width = static_cast<std::int32_t>(right - left),
                      .height = static_cast<std::int32_t>(bottom - top)};
}
} // namespace

struct GpuPassRecorder::PassState
{
    SDL_GPUCommandBuffer* commands = nullptr;
    SDL_GPURenderPass* pass = nullptr;
    GpuVertexBindings vertices;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    std::optional<GpuViewport> viewport{};
    // The scissor set so far, in the target's pixels: a render pass starts with the whole target, which is none.
    std::optional<GuiScissor> scissor{};
    const SDL_GPUBuffer* boundVertices = nullptr;
    bool palettesBound = false;
    const GpuTexture* texture = nullptr;
    // The draw whose uniforms were pushed last.
    const GpuQueuedDraw* uniforms = nullptr;
    // The size of the textures the pass draws into: the queue's viewports are the frame's, scaled to it.
    Core::PixelSize area{};
    // The frame's size, which the queue's viewports were given for.
    Core::PixelSize frameArea{};
    const GpuPassLook& look;
};

GpuPassRecorder::GpuPassRecorder(GpuPipelines& pipelines, const GpuTextureTable& textures,
                                 const GpuSkinnedMeshes& meshes, Core::Log& log)
    : m_pipelines(pipelines), m_textures(textures), m_meshes(meshes), m_log(log)
{
}

bool GpuPassRecorder::Record(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued,
                             const GpuVertexBindings& vertices, const GpuPassTarget& target, Core::PixelSize frameArea,
                             const glm::vec3& background, const GpuPassLook& look)
{
    SDL_GPUColorTargetInfo color{};
    color.texture = target.color;
    color.clear_color = SDL_FColor{background.x, background.y, background.z, target.clearAlpha};
    color.load_op = target.loadColor ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    color.store_op = target.resolved != nullptr ? SDL_GPU_STOREOP_RESOLVE_AND_STORE : SDL_GPU_STOREOP_STORE;
    color.resolve_texture = target.resolved;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = target.depth;
    depth.clear_depth = FarDepth;
    depth.load_op = target.clearDepth || queued.clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, target.color != nullptr ? 1 : 0, &depth);
    if (pass == nullptr)
    {
        m_log.Error("{}", SdlFailure("empezar un render pass del frame"));
        return false;
    }
    PassState state{.commands = commands,
                    .pass = pass,
                    .vertices = vertices,
                    .area = target.area,
                    .frameArea = frameArea,
                    .look = look};
    if (!look.inputs.empty())
        SDL_BindGPUFragmentSamplers(pass, FirstSlot + 1, look.inputs.data(),
                                    static_cast<std::uint32_t>(look.inputs.size()));
    if (!look.uniforms.empty())
        SDL_PushGPUFragmentUniformData(commands, SceneSlot, look.uniforms.data(),
                                       static_cast<std::uint32_t>(look.uniforms.size()));
    for (const GpuQueuedDraw& draw : queued.draws)
    {
        if (Records(look.draws, draw))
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
    std::optional<GuiScissor> scissor;
    if (draw.scissor.has_value())
    {
        scissor = TargetScissor(*draw.scissor, state.frameArea, state.area);
        if (scissor->width <= 0 || scissor->height <= 0)
            return;
    }
    if (pipeline != state.pipeline)
    {
        SDL_BindGPUGraphicsPipeline(state.pass, pipeline);
        state.pipeline = pipeline;
    }
    // Another view has the whole target, which is a pass's viewport until one is set.
    if (state.viewport != draw.viewport && !state.look.viewProjection.has_value())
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
    SetScissor(scissor, state);
    const GpuTexture* texture = draw.texture != nullptr ? draw.texture.get() : m_textures.White().get();
    if (texture != state.texture)
    {
        const SDL_GPUTextureSamplerBinding binding =
            state.look.filtered ? texture->FilteredBinding() : texture->Binding();
        SDL_BindGPUFragmentSamplers(state.pass, FirstSlot, &binding, 1);
        state.texture = texture;
    }
    PushDrawUniforms(draw, state);
    SDL_DrawGPUPrimitives(state.pass, static_cast<std::uint32_t>(draw.vertexCount), 1,
                          static_cast<std::uint32_t>(draw.firstVertex), 0);
}

// A scissor stays set until another is: a draw without one goes back to the whole target.
void GpuPassRecorder::SetScissor(const std::optional<GuiScissor>& scissor, PassState& state)
{
    if (scissor == state.scissor)
        return;
    const GuiScissor box =
        scissor.value_or(GuiScissor{.x = 0, .y = 0, .width = state.area.width, .height = state.area.height});
    const SDL_Rect rect{.x = box.x, .y = box.y, .w = box.width, .h = box.height};
    SDL_SetGPUScissor(state.pass, &rect);
    state.scissor = scissor;
}

bool GpuPassRecorder::BindVertices(const GpuQueuedDraw& draw, PassState& state) const
{
    SDL_GPUBufferBinding binding = state.vertices.models;
    if (draw.kind == GpuDrawKind::Sprite)
        binding = state.vertices.sprites;
    else if (draw.kind == GpuDrawKind::Gui)
        binding = state.vertices.gui;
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
        else if (draw.kind == GpuDrawKind::Gui)
            PushUniforms(state.commands, draw.gui);
        else
            PushUniforms(state.commands, draw.model, SurfaceOf(draw), state.look.viewProjection);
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
    if (draw.kind == GpuDrawKind::Gui)
    {
        return m_pipelines.Gui(draw.guiBlend);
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
