#include "Render/GuiDrawList.h"

#include "Render/TextureSlot.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Client::Render
{
GuiMeshId GuiDrawList::AddMesh(std::vector<GuiVertex> vertices, std::vector<std::uint32_t> indices)
{
    const GuiMeshId id{m_next++};
    m_meshes.emplace(id, Mesh{.vertices = std::move(vertices), .indices = std::move(indices)});
    return id;
}

void GuiDrawList::ReleaseMesh(GuiMeshId mesh)
{
    m_meshes.erase(mesh);
}

void GuiDrawList::Draw(const GuiDrawCommand& command)
{
    m_commands.push_back(command);
}

void GuiDrawList::ClipFrom(std::size_t first, const GuiScissor& box)
{
    for (std::size_t at = first; at < m_commands.size(); ++at)
    {
        std::optional<GuiScissor>& scissor = m_commands[at].scissor;
        const GuiScissor own = scissor.value_or(box);
        const std::int32_t left = std::max(own.x, box.x);
        const std::int32_t top = std::max(own.y, box.y);
        const std::int32_t right = std::min(own.x + own.width, box.x + box.width);
        const std::int32_t bottom = std::min(own.y + own.height, box.y + box.height);
        scissor =
            GuiScissor{.x = left, .y = top, .width = std::max(right - left, 0), .height = std::max(bottom - top, 0)};
    }
}

std::span<const GuiVertex> GuiDrawList::Vertices(GuiMeshId mesh) const
{
    const auto found = m_meshes.find(mesh);
    return found == m_meshes.end() ? std::span<const GuiVertex>{} : std::span<const GuiVertex>{found->second.vertices};
}

std::span<const std::uint32_t> GuiDrawList::Indices(GuiMeshId mesh) const
{
    const auto found = m_meshes.find(mesh);
    return found == m_meshes.end() ? std::span<const std::uint32_t>{}
                                   : std::span<const std::uint32_t>{found->second.indices};
}

std::span<const GuiDrawCommand> GuiDrawList::Commands() const
{
    return m_commands;
}

bool GuiDrawList::Uses(TextureSlot slot) const
{
    return std::ranges::any_of(m_commands,
                               [this, slot](const GuiDrawCommand& command) {
                                   return command.texture.has_value() && command.texture->value == slot.value &&
                                          !Vertices(command.mesh).empty();
                               });
}

void GuiDrawList::ClearCommands()
{
    m_commands.clear();
}

void GuiDrawList::AppendTriangles(GuiMeshId mesh, std::vector<GuiVertex>& out) const
{
    const auto vertices = Vertices(mesh);
    const auto indices = Indices(mesh);
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        if (indices[i] >= vertices.size() || indices[i + 1] >= vertices.size() || indices[i + 2] >= vertices.size())
        {
            continue;
        }
        out.push_back(vertices[indices[i]]);
        out.push_back(vertices[indices[i + 1]]);
        out.push_back(vertices[indices[i + 2]]);
    }
}
} // namespace Client::Render
