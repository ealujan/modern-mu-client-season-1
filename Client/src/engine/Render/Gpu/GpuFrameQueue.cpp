#include "Render/Gpu/GpuFrameQueue.h"

#include "Core/PixelSize.h"
#include "Math/HalfLifeMath.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/ModelDrawSwitches.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/PaletteRows.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int4.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
// The arenas are raw copies of the vertex arrays, as the GL backends upload them.
static_assert(std::is_trivially_copyable_v<Render::SpriteVertex>);
static_assert(std::is_trivially_copyable_v<Render::ModelVertex>);
static_assert(std::is_trivially_copyable_v<Render::GuiVertex>);
// SkinnedModel.vert.hlsl's FormulaWorld and FormulaAroundBones.
static_assert(static_cast<std::int32_t>(SkinFormula::World) == 1);
static_assert(static_cast<std::int32_t>(SkinFormula::AroundBones) == 2);

template <typename Vertex> void AppendVertices(std::vector<std::byte>& arena, std::span<const Vertex> vertices)
{
    const std::span<const std::byte> bytes = std::as_bytes(vertices);
    arena.insert(arena.end(), bytes.begin(), bytes.end());
}

// A skinned draw merges with nothing: each reads its own mesh's corners. Nor does a GUI draw: each has its own
// translation and scissor.
bool SameState(const GpuQueuedDraw& a, const GpuQueuedDraw& b)
{
    if (a.kind != b.kind || a.kind == GpuDrawKind::SkinnedModel || a.kind == GpuDrawKind::Gui ||
        a.texture != b.texture || a.viewport != b.viewport)
        return false;
    if (a.kind == GpuDrawKind::Sprite)
        return a.spriteBlend == b.spriteBlend && a.sprite == b.sprite;
    return a.modelPipeline == b.modelPipeline && a.model == b.model && a.throwsShadow == b.throwsShadow;
}

// GlModelRenderer::SetViewProjection: Eye is the projection alone (the vertices are already in eye space), World adds
// the view, and the eye depth is read off the view's third row.
GpuModelUniforms ModelUniformsOf(const Pass3D& pass, ModelCoordinateSpace space)
{
    GpuModelUniforms uniforms;
    if (space == ModelCoordinateSpace::Eye)
    {
        uniforms.viewProjection = pass.projection;
        return uniforms;
    }
    uniforms.world = true;
    uniforms.viewProjection = pass.projection * pass.view;
    uniforms.eyeDepthAxis = glm::vec3(pass.view[0][2], pass.view[1][2], pass.view[2][2]);
    uniforms.eyeDepthOffset = pass.view[3][2];
    return uniforms;
}

// A model draw of `command`, but where its vertices are.
GpuQueuedDraw ModelDrawOf(const ModelBatch& batch, const ModelDrawCommand& command, const GpuTextureLookup& lookup)
{
    const Pass3D& pass = batch.Pass();
    const ModelDrawSwitches switches = SwitchesOf(command);
    std::shared_ptr<const GpuTexture> texture;
    if (command.state.texture.has_value())
        texture = lookup(*command.state.texture);
    GpuQueuedDraw draw;
    draw.kind = GpuDrawKind::Model;
    draw.modelPipeline = PipelineKeyOf(command);
    draw.model = ModelUniformsOf(pass, command.state.space);
    draw.model.textured = texture != nullptr && switches.texture2d;
    draw.model.alphaTest = switches.alphaTest;
    draw.model.textureAdd = switches.textureAdd;
    draw.model.fog = command.fog;
    draw.throwsShadow = command.state.throwsShadow;
    draw.texture = std::move(texture);
    // GL's numbers, unchanged: x and y from the bottom-left (Pass3D::viewport).
    draw.viewport =
        GpuViewport{.x = pass.viewport.x, .y = pass.viewport.y, .width = pass.viewport.z, .height = pass.viewport.w};
    return draw;
}

SkinnedDrawUniforms SkinnedUniformsOf(const SkinnedDraw& skinned, std::size_t firstPaletteRow)
{
    const GroundProjection ground = skinned.recipe.ground.value_or(GroundProjection{});
    return SkinnedDrawUniforms{.position = skinned.recipe.position,
                               .scale = skinned.recipe.scale,
                               .formula = static_cast<std::int32_t>(skinned.recipe.formula),
                               .boneScale = skinned.recipe.boneScale,
                               .firstPaletteRow = static_cast<std::uint32_t>(firstPaletteRow),
                               .lit = skinned.look.lit ? 1 : 0,
                               .color = skinned.look.color,
                               .uvShift = skinned.look.uvShift,
                               .flattened = skinned.recipe.ground.has_value() ? 1 : 0,
                               .groundSpread = ground.spread,
                               .groundOrigin = ground.origin};
}
} // namespace

void GpuFrameQueue::Clear()
{
    m_passes.clear();
    m_sceneEnd.reset();
    m_passEnded = false;
    m_spriteBytes.clear();
    m_modelBytes.clear();
    m_guiBytes.clear();
    m_paletteRows.clear();
}

void GpuFrameQueue::EndScene()
{
    if (m_sceneEnd.has_value())
        return;
    m_sceneEnd = m_passes.size();
    m_passEnded = true;
}

std::optional<std::size_t> GpuFrameQueue::SceneEnd() const
{
    return m_sceneEnd;
}

GpuQueuedPass& GpuFrameQueue::CurrentPass()
{
    if (m_passes.empty() || m_passEnded)
    {
        m_passes.emplace_back();
        m_passEnded = false;
    }
    return m_passes.back();
}

void GpuFrameQueue::Push(GpuQueuedDraw draw)
{
    GpuQueuedPass& pass = CurrentPass();
    if (!pass.draws.empty())
    {
        GpuQueuedDraw& last = pass.draws.back();
        if (SameState(last, draw) && last.firstVertex + last.vertexCount == draw.firstVertex)
        {
            last.vertexCount += draw.vertexCount;
            return;
        }
    }
    pass.draws.push_back(std::move(draw));
}

void GpuFrameQueue::AddSprites(const SpriteBatch& batch, const GpuTextureLookup& lookup)
{
    const std::size_t arenaFirstVertex = m_spriteBytes.size() / sizeof(SpriteVertex);
    AppendVertices(m_spriteBytes, batch.Vertices());
    // GlRenderer::Upload: gluOrtho2D(0, W, 0, H) over the window's pixels, and the viewport is all of them.
    const Core::PixelSize screen = batch.PixelScreen();
    const glm::mat4 projection =
        glm::ortho(0.0f, static_cast<float>(screen.width), 0.0f, static_cast<float>(screen.height));
    const GpuViewport viewport{.x = 0, .y = 0, .width = screen.width, .height = screen.height};
    for (const DrawCommand& command : batch.Commands())
    {
        if (command.vertexCount == 0)
            continue;
        std::shared_ptr<const GpuTexture> texture;
        if (command.texture.has_value())
        {
            texture = lookup(*command.texture);
            if (texture == nullptr)
                continue;
        }
        GpuQueuedDraw draw;
        draw.kind = GpuDrawKind::Sprite;
        draw.spriteBlend = command.blend;
        draw.sprite =
            GpuSpriteUniforms{.projection = projection, .textured = texture != nullptr, .alphaTest = command.alphaTest};
        draw.texture = std::move(texture);
        draw.viewport = viewport;
        draw.firstVertex = arenaFirstVertex + command.firstVertex;
        draw.vertexCount = command.vertexCount;
        Push(std::move(draw));
    }
}

void GpuFrameQueue::AddGuiDraw(GpuQueuedDraw draw, std::span<const GuiVertex> triangles)
{
    draw.kind = GpuDrawKind::Gui;
    draw.firstVertex = m_guiBytes.size() / sizeof(GuiVertex);
    draw.vertexCount = triangles.size();
    AppendVertices(m_guiBytes, triangles);
    Push(std::move(draw));
}

void GpuFrameQueue::StartPassFor(const ModelBatch& batch)
{
    if (!batch.InitializesMaterial() || !batch.Pass().clearDepth)
        return;
    if (m_passes.empty() || !m_passes.back().draws.empty() || m_passEnded)
        m_passes.emplace_back();
    m_passEnded = false;
    m_passes.back().clearDepth = true;
}

void GpuFrameQueue::AddModelDraw(const ModelBatch& batch, const ModelDrawCommand& command,
                                 const GpuTextureLookup& lookup, std::size_t arenaFirstVertex)
{
    GpuQueuedDraw draw = ModelDrawOf(batch, command, lookup);
    draw.firstVertex = arenaFirstVertex + command.firstVertex;
    draw.vertexCount = command.vertexCount;
    Push(std::move(draw));
}

void GpuFrameQueue::AddSkinnedDraw(const ModelBatch& batch, const ModelDrawCommand& command,
                                   const GpuTextureLookup& lookup, const GpuSkinnedMeshLookup& meshes,
                                   std::size_t firstRow)
{
    const SkinnedDraw& skinned = *command.skinned;
    const std::optional<std::size_t> bonesNeeded = meshes(skinned.key);
    const std::span<const Math::BoneTransform> palette = batch.Palette(skinned.palette);
    if (!bonesNeeded.has_value() || palette.empty() || palette.size() < *bonesNeeded)
        return;
    GpuQueuedDraw draw = ModelDrawOf(batch, command, lookup);
    draw.kind = GpuDrawKind::SkinnedModel;
    draw.mesh = skinned.key;
    draw.skinned = SkinnedUniformsOf(skinned, firstRow + FirstPaletteRow(batch, palette));
    draw.firstVertex = 0;
    draw.vertexCount = command.vertexCount;
    Push(std::move(draw));
}

void GpuFrameQueue::AddModels(const ModelBatch& batch, const GpuTextureLookup& lookup,
                              const GpuSkinnedMeshLookup& meshes)
{
    StartPassFor(batch);
    const std::size_t arenaFirstVertex = m_modelBytes.size() / sizeof(ModelVertex);
    AppendVertices(m_modelBytes, batch.Vertices());
    const std::size_t firstRow = m_paletteRows.size();
    if (batch.SkinnedDrawCount() > 0)
        AppendPaletteRows(m_paletteRows, batch.PaletteBones());
    for (const ModelDrawCommand& command : batch.Commands())
    {
        // Only Draw draws: the partial operations and the bindings change nothing a draw does not set again.
        if (command.operation != ModelStateOperation::Draw || command.vertexCount == 0)
            continue;
        if (command.skinned.has_value())
            AddSkinnedDraw(batch, command, lookup, meshes, firstRow);
        else
            AddModelDraw(batch, command, lookup, arenaFirstVertex);
    }
}

void GpuFrameQueue::AddModels(const ModelBatch& batch, const GpuTextureLookup& lookup)
{
    AddModels(batch, lookup, [](MeshKey) { return std::optional<std::size_t>{}; });
}

std::span<const GpuQueuedPass> GpuFrameQueue::Passes() const
{
    return m_passes;
}

std::span<const std::byte> GpuFrameQueue::SpriteVertexBytes() const
{
    return m_spriteBytes;
}

std::span<const std::byte> GpuFrameQueue::ModelVertexBytes() const
{
    return m_modelBytes;
}

std::span<const std::byte> GpuFrameQueue::GuiVertexBytes() const
{
    return m_guiBytes;
}

std::span<const std::byte> GpuFrameQueue::PaletteRowBytes() const
{
    return std::as_bytes(std::span(m_paletteRows));
}

std::size_t GpuFrameQueue::DrawCount() const
{
    std::size_t total = 0;
    for (const GpuQueuedPass& pass : m_passes)
        total += pass.draws.size();
    return total;
}
} // namespace Client::Render::Gpu
