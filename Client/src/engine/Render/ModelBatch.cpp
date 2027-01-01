#include "Render/ModelBatch.h"

#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/TextureEnvMode.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <utility>

namespace Client::Render
{
void ModelBatch::Begin(const Pass3D& pass, bool initializeMaterial)
{
    ++m_stateSerial;
    m_pass = pass;
    m_initializeMaterial = initializeMaterial;
    m_state = ModelDrawState{};
    if (initializeMaterial)
        m_fog.reset();
    m_vertexCount = 0;
    m_commands.clear();
    m_paletteBones.clear();
    m_palettes.clear();
    m_skinnedDraws = 0;
}

void ModelBatch::SetState(const ModelDrawState& state)
{
    ++m_stateSerial;
    m_state = state;
}

void ModelBatch::ApplyOperation(const ModelDrawState& state, ModelStateOperation operation)
{
    ++m_stateSerial;
    m_state = state;
    ModelDrawCommand command = NewDraw();
    command.operation = operation;
    m_commands.push_back(command);
}

void ModelBatch::OpenTheDraw(std::size_t corners)
{
    if (m_openSerial != m_stateSerial || m_openCommands != m_commands.size())
    {
        if (!ContinuesTheLastDraw())
            m_commands.push_back(NewDraw());
        m_openSerial = m_stateSerial;
        m_openCommands = m_commands.size();
    }
    m_commands.back().vertexCount += corners;
}

void ModelBatch::Triangle(const std::array<ModelVertex, 3>& corners)
{
    OpenTheDraw(corners.size());
    std::ranges::copy(corners, Room(corners.size()).begin());
}

void ModelBatch::QuadTriangles(const std::array<ModelVertex, 4>& corners)
{
    Triangle({corners[0], corners[1], corners[2]});
    Triangle({corners[0], corners[2], corners[3]});
}

std::span<ModelVertex> ModelBatch::Triangles(std::size_t count)
{
    constexpr std::size_t Corners = 3;
    if (count == 0)
        return {};
    OpenTheDraw(count * Corners);
    return Room(count * Corners);
}

PaletteId ModelBatch::AddPalette(std::span<const Math::BoneTransform> bones)
{
    const auto id = static_cast<PaletteId>(m_palettes.size());
    m_palettes.emplace_back(m_paletteBones.size(), bones.size());
    m_paletteBones.insert(m_paletteBones.end(), bones.begin(), bones.end());
    return id;
}

std::span<const Math::BoneTransform> ModelBatch::Palette(PaletteId id) const
{
    const auto index = static_cast<std::size_t>(id);
    if (index >= m_palettes.size())
        return {};
    const auto [first, count] = m_palettes[index];
    return std::span(m_paletteBones).subspan(first, count);
}

std::span<const Math::BoneTransform> ModelBatch::PaletteBones() const
{
    return m_paletteBones;
}

void ModelBatch::SkinnedTriangles(MeshKey key, const Data::Models::Mesh& mesh, PaletteId palette,
                                  const SkinRecipe& recipe, const SkinnedLook& look)
{
    constexpr std::size_t Corners = 3;
    if (mesh.triangles.empty())
        return;
    ModelDrawCommand command = NewDraw();
    command.vertexCount = mesh.triangles.size() * Corners;
    command.skinned = SkinnedDraw{.key = key, .mesh = &mesh, .palette = palette, .recipe = recipe, .look = look};
    m_commands.push_back(command);
    ++m_skinnedDraws;
}

void ModelBatch::AppendRange(const ModelDrawCommand& like, std::span<const ModelVertex> vertices)
{
    const std::span<ModelVertex> room = AppendRange(like, vertices.size());
    std::ranges::copy(vertices, room.begin());
}

std::span<ModelVertex> ModelBatch::AppendRange(const ModelDrawCommand& like, std::size_t corners)
{
    const bool continues =
        like.operation == ModelStateOperation::Draw && !m_commands.empty() && !m_commands.back().skinned.has_value() &&
        m_commands.back().operation == ModelStateOperation::Draw && m_commands.back().state == like.state &&
        m_commands.back().fog == like.fog && m_commands.back().textureEnv == like.textureEnv;
    if (!continues)
    {
        ModelDrawCommand command = like;
        command.skinned.reset();
        command.firstVertex = m_vertexCount;
        command.vertexCount = 0;
        m_commands.push_back(command);
    }
    // The cached "last range is open" no longer holds: it may have another state than the current one.
    m_openCommands = std::numeric_limits<std::size_t>::max();
    m_commands.back().vertexCount += corners;
    return Room(corners);
}

void ModelBatch::SetFog(const std::optional<ModelFog>& fog)
{
    if (m_fog == fog)
        return;
    m_fog = fog;
    // 42b0a0/42b0f0: the toggle exists even if no other draw follows.
    ModelDrawCommand command = NewDraw();
    command.operation = ModelStateOperation::Fog;
    m_commands.push_back(command);
}

const std::optional<ModelFog>& ModelBatch::Fog() const
{
    return m_fog;
}

void ModelBatch::SetTextureEnv(TextureEnvMode mode)
{
    if (m_textureEnv == mode)
        return;
    m_textureEnv = mode;
    // 548a06/548a4a: the change and the restore exist even if no other draw follows.
    ModelDrawCommand command = NewDraw();
    command.operation = ModelStateOperation::TextureEnv;
    m_commands.push_back(command);
}

TextureEnvMode ModelBatch::TextureEnv() const
{
    return m_textureEnv;
}

bool ModelBatch::ContinuesTheLastDraw() const
{
    if (m_commands.empty())
        return false;
    const ModelDrawCommand& last = m_commands.back();
    return last.operation == ModelStateOperation::Draw && !last.skinned.has_value() && last.state == m_state &&
           last.fog == m_fog && last.textureEnv == m_textureEnv;
}

ModelDrawCommand ModelBatch::NewDraw() const
{
    return ModelDrawCommand{.state = m_state,
                            .firstVertex = m_vertexCount,
                            .vertexCount = 0,
                            .operation = ModelStateOperation::Draw,
                            .fog = m_fog,
                            .textureEnv = m_textureEnv};
}

std::span<ModelVertex> ModelBatch::Room(std::size_t corners)
{
    const std::size_t first = m_vertexCount;
    m_vertexCount += corners;
    if (m_vertices.size() < m_vertexCount)
        m_vertices.resize(std::max(m_vertexCount, 2 * m_vertices.size()));
    return std::span(m_vertices).subspan(first, corners);
}

const Pass3D& ModelBatch::Pass() const
{
    return m_pass;
}

std::span<const ModelVertex> ModelBatch::Vertices() const
{
    return std::span(m_vertices).first(m_vertexCount);
}

std::span<const ModelDrawCommand> ModelBatch::Commands() const
{
    return m_commands;
}
} // namespace Client::Render
