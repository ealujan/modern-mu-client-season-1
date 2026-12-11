#pragma once

#include "GpuApi.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace Client::Render::Gpu
{
// The texture a slot holds, or null when the slot is empty (the frame target's lookup warns once per slot).
using GpuTextureLookup = std::function<std::shared_ptr<const GpuTexture>(TextureSlot)>;

// What GlRenderer's program is given for a range.
struct GpuSpriteUniforms
{
    glm::mat4 projection{1.0f};
    bool textured = false;
    bool alphaTest = false;

    friend bool operator==(const GpuSpriteUniforms&, const GpuSpriteUniforms&) = default;
};

// What GlModelRenderer's program is given for a draw. The fog is on when it holds a value.
struct GpuModelUniforms
{
    // The projection (Eye) or projection * view (World) of the draw's coordinate space.
    glm::mat4 viewProjection{1.0f};
    glm::vec3 eyeDepthAxis{0.0f, 0.0f, 1.0f};
    float eyeDepthOffset = 0.0f;
    bool textured = false;
    bool alphaTest = false;
    bool textureAdd = false;
    std::optional<ModelFog> fog;

    friend bool operator==(const GpuModelUniforms&, const GpuModelUniforms&) = default;
};

enum class GpuDrawKind : std::uint8_t
{
    Sprite,
    Model,
};

// One draw call of the replay. A sprite draw reads `spriteBlend` and `sprite`, a model draw `modelPipeline` and
// `model`; the other pair stays at its defaults. Null `texture` means "bind the white texture".
struct GpuQueuedDraw
{
    GpuDrawKind kind = GpuDrawKind::Sprite;
    BlendMode spriteBlend = BlendMode::Alpha;
    ModelPipelineKey modelPipeline;
    std::shared_ptr<const GpuTexture> texture;
    GpuSpriteUniforms sprite;
    GpuModelUniforms model;
    GpuViewport viewport;
    // In vertices, inside the arena of its kind (SpriteVertexBytes or ModelVertexBytes).
    std::size_t firstVertex = 0;
    std::size_t vertexCount = 0;
};

// The draws between two depth clears, in order.
struct GpuQueuedPass
{
    bool clearDepth = false;
    std::vector<GpuQueuedDraw> draws;
};

// A frame's sprite and model flushes as data, for Task 5's frame target to replay in one command buffer. It makes no
// SDL calls. Draws are never reordered; only adjacent draws of the same kind with the same pipeline, texture, uniforms
// and viewport and contiguous vertices are merged.
class GPU_API GpuFrameQueue
{
public:
    void Clear();
    // A range whose slot is empty is skipped, as GlSpriteRenderer does.
    void AddSprites(const SpriteBatch& batch, const GpuTextureLookup& lookup);
    // A draw whose slot is empty draws untextured (Q-C29). A batch that initializes the material and clears depth
    // starts a new pass.
    void AddModels(const ModelBatch& batch, const GpuTextureLookup& lookup);

    // The render scale's mark (SceneCanvas::endScene): the passes queued so far are the scene, and the next draw starts
    // a pass of its own. Only the first call before Clear counts.
    void EndScene();
    // How many passes came before the mark; empty without one.
    [[nodiscard]] std::optional<std::size_t> SceneEnd() const;

    [[nodiscard]] std::span<const GpuQueuedPass> Passes() const;
    [[nodiscard]] std::span<const std::byte> SpriteVertexBytes() const;
    [[nodiscard]] std::span<const std::byte> ModelVertexBytes() const;
    // The draws queued, after merging.
    [[nodiscard]] std::size_t DrawCount() const;

private:
    GpuQueuedPass& CurrentPass();
    void StartPassFor(const ModelBatch& batch);
    // Appends `draw`, or grows the last draw of the current pass when they match.
    void Push(GpuQueuedDraw draw);
    void AddModelDraw(const ModelBatch& batch, const ModelDrawCommand& command, const GpuTextureLookup& lookup,
                      std::size_t arenaFirstVertex);

    std::vector<GpuQueuedPass> m_passes;
    std::optional<std::size_t> m_sceneEnd;
    // Set by EndScene: the next draw or depth clear opens a pass, so nothing after the mark joins the scene's.
    bool m_passEnded = false;
    std::vector<std::byte> m_spriteBytes;
    std::vector<std::byte> m_modelBytes;
};
} // namespace Client::Render::Gpu
