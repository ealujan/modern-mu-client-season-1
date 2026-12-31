#pragma once

#include "GpuApi.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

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
    // Whether the vertices are places in the world; the effects' own are in the eye's space.
    bool world = false;
    std::optional<ModelFog> fog;

    friend bool operator==(const GpuModelUniforms&, const GpuModelUniforms&) = default;
};

// What Gui.vert.hlsl and Gui.frag.hlsl are given for a command: the screen's size and the command's translation, the
// sprites' projection and whether its blend's vertices are the ported 2D's (Render::UsesSpriteSpace), whether it has a
// texture, and its blend's alpha reference (Render::AlphaReferenceOf).
struct GpuGuiUniforms
{
    glm::vec2 screen{1.0f};
    glm::vec2 translation{0.0f};
    glm::mat4 projection{1.0f};
    bool spriteSpace = false;
    bool textured = false;
    float alphaReference = AlphaReferenceOf(GuiBlend::Premultiplied);

    friend bool operator==(const GpuGuiUniforms&, const GpuGuiUniforms&) = default;
};

// SkinnedModel.vert.hlsl's SkinnedDrawUniforms, byte for byte: a skinned draw's Render::SkinRecipe and
// Render::SkinnedLook, and the row of the frame's palettes where its palette starts (GpuFrameQueue::PaletteRowBytes).
// `formula` is the SkinFormula's value, `lit` and `flattened` (a recipe with a ground) 0 or 1. Vulkan 1.0's uniform
// layout puts a float3 on 16 bytes.
struct SkinnedDrawUniforms
{
    glm::vec3 position{};
    float scale = 1.0f;
    std::int32_t formula = 0;
    float boneScale = 1.0f;
    std::uint32_t firstPaletteRow = 0;
    std::int32_t lit = 0;
    Color color{};
    glm::vec2 uvShift{};
    std::int32_t flattened = 0;
    float groundSpread = 0.0f;
    glm::vec3 groundOrigin{};
    float unused = 0.0f;

    friend bool operator==(const SkinnedDrawUniforms&, const SkinnedDrawUniforms&) = default;
};
static_assert(sizeof(SkinnedDrawUniforms) == 80);
static_assert(offsetof(SkinnedDrawUniforms, formula) == 16);
static_assert(offsetof(SkinnedDrawUniforms, color) == 32);
static_assert(offsetof(SkinnedDrawUniforms, uvShift) == 48);
static_assert(offsetof(SkinnedDrawUniforms, groundOrigin) == 64);

enum class GpuDrawKind : std::uint8_t
{
    Sprite,
    Model,
    SkinnedModel,
    Gui,
};

// One draw call of the replay. A sprite draw reads `spriteBlend` and `sprite`, a model draw `modelPipeline` and
// `model`, and a skinned model draw those two, `mesh` and `skinned`; a GUI draw reads `guiBlend`, `gui` and `scissor`;
// the rest stays at its defaults. Null `texture` means "bind the white texture".
struct GpuQueuedDraw
{
    GpuDrawKind kind = GpuDrawKind::Sprite;
    BlendMode spriteBlend = BlendMode::Alpha;
    GuiBlend guiBlend = GuiBlend::Premultiplied;
    ModelPipelineKey modelPipeline;
    std::shared_ptr<const GpuTexture> texture;
    GpuSpriteUniforms sprite;
    GpuModelUniforms model;
    MeshKey mesh;
    SkinnedDrawUniforms skinned;
    GpuGuiUniforms gui;
    // ModelDrawState::throwsShadow.
    bool throwsShadow = true;
    // A GUI draw's, in pixels of the frame from the top left; none draws over the whole target.
    std::optional<GuiScissor> scissor;
    GpuViewport viewport;
    // In vertices, inside the arena of its kind (SpriteVertexBytes, ModelVertexBytes or GuiVertexBytes), or of the
    // mesh's corners.
    std::size_t firstVertex = 0;
    std::size_t vertexCount = 0;
};

// How many bones a palette must hold for a skinned mesh (GpuSkinnedMeshes::BonesNeeded), or std::nullopt when the
// mesh's corners are not on the GPU.
using GpuSkinnedMeshLookup = std::function<std::optional<std::size_t>(MeshKey)>;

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
    // starts a new pass. A skinned draw is queued when `meshes` has its mesh on the GPU and its palette holds every
    // bone the mesh names; else it is left out, as ExpandSkinnedDraws leaves out a draw without its bones. A batch with
    // skinned draws adds its palettes to the frame's.
    void AddModels(const ModelBatch& batch, const GpuTextureLookup& lookup, const GpuSkinnedMeshLookup& meshes);
    // The same without meshes on the GPU: every skinned draw is left out.
    void AddModels(const ModelBatch& batch, const GpuTextureLookup& lookup);

    // A GUI command's triangles (three GuiVertex each, from GpuGuiRenderer) and the draw that reads them: the draw's
    // first vertex and count are set here. It is queued after what came before it, so it goes over it.
    void AddGuiDraw(GpuQueuedDraw draw, std::span<const GuiVertex> triangles);

    // The render scale's mark (SceneCanvas::endScene): the passes queued so far are the scene, and the next draw starts
    // a pass of its own. Only the first call before Clear counts.
    void EndScene();
    // How many passes came before the mark; empty without one.
    [[nodiscard]] std::optional<std::size_t> SceneEnd() const;

    [[nodiscard]] std::span<const GpuQueuedPass> Passes() const;
    [[nodiscard]] std::span<const std::byte> SpriteVertexBytes() const;
    [[nodiscard]] std::span<const std::byte> ModelVertexBytes() const;
    [[nodiscard]] std::span<const std::byte> GuiVertexBytes() const;
    // The palettes of the batches with skinned draws, one after the other: three float4 rows a bone, row r being
    // (m[0][r], m[1][r], m[2][r], m[3][r]) of its Math::BoneTransform.
    [[nodiscard]] std::span<const std::byte> PaletteRowBytes() const;
    // The draws queued, after merging.
    [[nodiscard]] std::size_t DrawCount() const;

private:
    GpuQueuedPass& CurrentPass();
    void StartPassFor(const ModelBatch& batch);
    // Appends `draw`, or grows the last draw of the current pass when they match.
    void Push(GpuQueuedDraw draw);
    void AddModelDraw(const ModelBatch& batch, const ModelDrawCommand& command, const GpuTextureLookup& lookup,
                      std::size_t arenaFirstVertex);
    // `firstRow` is the row where the batch's palettes start.
    void AddSkinnedDraw(const ModelBatch& batch, const ModelDrawCommand& command, const GpuTextureLookup& lookup,
                        const GpuSkinnedMeshLookup& meshes, std::size_t firstRow);

    std::vector<GpuQueuedPass> m_passes;
    std::optional<std::size_t> m_sceneEnd;
    // Set by EndScene: the next draw or depth clear opens a pass, so nothing after the mark joins the scene's.
    bool m_passEnded = false;
    std::vector<std::byte> m_spriteBytes;
    std::vector<std::byte> m_modelBytes;
    std::vector<std::byte> m_guiBytes;
    std::vector<glm::vec4> m_paletteRows;
};
} // namespace Client::Render::Gpu
