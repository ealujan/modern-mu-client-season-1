#pragma once

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/GuiDrawList.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

// How a frame's queued passes become SDL GPU render passes.
namespace Client::Render::Gpu
{
class GpuSkinnedMeshes;
class GpuTextureTable;

// The buffers a replay's draws read: the vertex arenas, and the palettes of the skinned draws.
struct GpuVertexBindings
{
    SDL_GPUBufferBinding sprites{};
    SDL_GPUBufferBinding models{};
    SDL_GPUBufferBinding gui{};
    SDL_GPUBufferBinding palettes{};
};

// The textures a render pass draws into, the frame's or the scene's, and how it starts.
struct GpuPassTarget
{
    SDL_GPUTexture* color = nullptr;
    SDL_GPUTexture* depth = nullptr;
    Core::PixelSize area{};
    bool loadColor = false;
    bool clearDepth = false;
    // Where a multisampled color goes, averaged, when the pass ends; null for none.
    SDL_GPUTexture* resolved = nullptr;
    // What a cleared color's alpha starts from.
    float clearAlpha = 1.0f;
};

// Which of the queue's draws a pass records.
enum class GpuPassDraws : std::uint8_t
{
    All,
    // Without the flat black shadows, which the sun's replace.
    WithoutFlatShadows,
    // What writes depth in the world, for the depth the effects read.
    Solids,
    // The solids that are meshes: the ground takes shadow and throws none.
    Casters,
};

// How a pass of the scene's effects records the queue; the default is the frame as it always was.
struct GpuPassLook
{
    GpuPassDraws draws = GpuPassDraws::All;
    // The sun's instead of the draws' own, over the whole target.
    std::optional<glm::mat4> viewProjection{};
    // The textures' smaller levels.
    bool filtered = false;
    // What SceneModel.frag.hlsl reads after the image, and its second uniform block.
    std::span<const SDL_GPUTextureSamplerBinding> inputs{};
    std::span<const std::byte> uniforms{};
};

// Records queued passes: each draw sets only the pipeline, viewport, scissor, vertices, texture and uniforms that
// changed since the draw before it. A model pipeline that cannot be made is logged once per key, and its draws are left
// out.
class GpuPassRecorder
{
public:
    // All of them outlive it.
    GpuPassRecorder(GpuPipelines& pipelines, const GpuTextureTable& textures, const GpuSkinnedMeshes& meshes,
                    Core::Log& log);

    // One render pass into `target` with `queued`'s draws: the color cleared to `background` unless the target loads
    // it, the depth cleared where the target or the pass asks. The queue's viewports are given for `frameArea` and
    // scaled to a smaller target. False, after logging, when the pass cannot begin.
    bool Record(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued, const GpuVertexBindings& vertices,
                const GpuPassTarget& target, Core::PixelSize frameArea, const glm::vec3& background,
                const GpuPassLook& look = {});

private:
    // What a render pass has set so far, so that a draw sets only what changed.
    struct PassState;

    void RecordDraw(const GpuQueuedDraw& draw, PassState& state);
    // Binds the draw's vertices (and a skinned draw's palettes); false, binding nothing, when they are not there.
    bool BindVertices(const GpuQueuedDraw& draw, PassState& state) const;
    // Sets the pass's scissor to `scissor`, or back to the whole target for none, when it is not already.
    static void SetScissor(const std::optional<GuiScissor>& scissor, PassState& state);
    void PushDrawUniforms(const GpuQueuedDraw& draw, PassState& state) const;
    // Null after logging, once per key, that the pipeline could not be made.
    [[nodiscard]] SDL_GPUGraphicsPipeline* PipelineOf(const GpuQueuedDraw& draw);

    GpuPipelines& m_pipelines;
    const GpuTextureTable& m_textures;
    const GpuSkinnedMeshes& m_meshes;
    Core::Log& m_log;
    std::vector<std::pair<GpuDrawKind, ModelPipelineKey>> m_failedModelPipelines;
};
} // namespace Client::Render::Gpu
