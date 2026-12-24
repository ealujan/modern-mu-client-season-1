#include "Render/GuiDrawList.h"

#include <cstdint>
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

void GuiDrawList::ClearCommands()
{
    m_commands.clear();
}
} // namespace Client::Render
