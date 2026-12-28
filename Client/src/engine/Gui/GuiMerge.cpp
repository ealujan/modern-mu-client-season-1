#include "Gui/GuiMerge.h"

#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// Two boxes that share a side share no pixel.
bool Overlap(glm::vec2 least, glm::vec2 most, glm::vec2 otherLeast, glm::vec2 otherMost)
{
    return least.x < otherMost.x && otherLeast.x < most.x && least.y < otherMost.y && otherLeast.y < most.y;
}

// The pieces of `group` in one mesh, each at its place.
std::pair<std::vector<Render::GuiVertex>, std::vector<std::uint32_t>> Join(std::span<const GuiMerge::Piece> pieces)
{
    std::size_t vertexCount = 0;
    std::size_t indexCount = 0;
    for (const GuiMerge::Piece& piece : pieces)
    {
        vertexCount += piece.vertices.size();
        indexCount += piece.indices.size();
    }
    std::vector<Render::GuiVertex> vertices;
    vertices.reserve(vertexCount);
    std::vector<std::uint32_t> indices;
    indices.reserve(indexCount);
    for (const GuiMerge::Piece& piece : pieces)
    {
        const auto first = static_cast<std::uint32_t>(vertices.size());
        for (const std::uint32_t index : piece.indices)
            indices.push_back(first + index);
        for (Render::GuiVertex vertex : piece.vertices)
        {
            vertex.position += piece.at;
            vertices.push_back(vertex);
        }
    }
    return {std::move(vertices), std::move(indices)};
}
} // namespace

GuiMerge::~GuiMerge()
{
    Release();
}

void GuiMerge::Begin()
{
    m_groups.clear();
    m_used = 0;
}

void GuiMerge::Add(const Piece& piece)
{
    if (piece.vertices.empty())
        return;
    for (Group& group : m_groups | std::views::reverse)
    {
        const Piece& first = group.pieces.front();
        if (first.texture == piece.texture && first.scissor == piece.scissor)
        {
            group.pieces.push_back(piece);
            group.least = glm::min(group.least, piece.at + piece.least);
            group.most = glm::max(group.most, piece.at + piece.most);
            return;
        }
        if (LiesOver(group, piece))
            break;
    }
    m_groups.push_back({.pieces = {piece}, .least = piece.at + piece.least, .most = piece.at + piece.most});
}

void GuiMerge::DrawInto(Render::GuiDrawList& list)
{
    if (m_list != &list)
    {
        Release();
        m_list = &list;
    }
    for (const Group& group : m_groups)
    {
        if (m_used == m_kept.size())
            m_kept.push_back({});
        Kept& kept = m_kept[m_used++];
        if (!SamePieces(kept, group))
        {
            if (!kept.pieces.empty())
                list.ReleaseMesh(kept.mesh);
            kept.pieces.clear();
            for (const Piece& piece : group.pieces)
                kept.pieces.push_back({.geometry = piece.geometry, .at = piece.at});
            auto [vertices, indices] = Join(group.pieces);
            kept.mesh = list.AddMesh(std::move(vertices), std::move(indices));
        }
        const Piece& first = group.pieces.front();
        list.Draw({.mesh = kept.mesh, .translation = {}, .texture = first.texture, .scissor = first.scissor});
    }
    m_groups.clear();
}

void GuiMerge::End()
{
    for (std::size_t unused = m_used; unused < m_kept.size(); ++unused)
        m_list->ReleaseMesh(m_kept[unused].mesh);
    m_kept.resize(m_used);
}

bool GuiMerge::Holds(std::uint64_t geometry) const
{
    return std::ranges::any_of(
        m_groups, [geometry](const Group& group)
        { return std::ranges::find(group.pieces, geometry, &Piece::geometry) != group.pieces.end(); });
}

bool GuiMerge::Uses(Render::TextureSlot texture) const
{
    return std::ranges::any_of(m_groups,
                               [texture](const Group& group) { return group.pieces.front().texture == texture; });
}

const Render::GuiDrawList* GuiMerge::List() const
{
    return m_kept.empty() ? nullptr : m_list;
}

bool GuiMerge::LiesOver(const Group& group, const Piece& piece)
{
    const glm::vec2 least = piece.at + piece.least;
    const glm::vec2 most = piece.at + piece.most;
    return Overlap(group.least, group.most, least, most) &&
           std::ranges::any_of(group.pieces, [least, most](const Piece& other)
                               { return Overlap(other.at + other.least, other.at + other.most, least, most); });
}

bool GuiMerge::SamePieces(const Kept& kept, const Group& group)
{
    return std::ranges::equal(kept.pieces, group.pieces, [](const Placed& placed, const Piece& piece)
                              { return placed.geometry == piece.geometry && placed.at == piece.at; });
}

void GuiMerge::Release()
{
    for (const Kept& kept : m_kept)
        m_list->ReleaseMesh(kept.mesh);
    m_kept.clear();
}
} // namespace Client::Gui
