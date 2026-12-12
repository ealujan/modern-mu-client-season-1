#pragma once

#include "EngineApi.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

// The GUI's drawing as data, without RmlUi or a backend: the host writes it, Gl and Gpu draw it. Meshes live until
// released (RmlUi's compiled geometry); commands live until the next flush.
namespace Client::Render
{
// Position in the document's pixels; the color is premultiplied RGBA bytes (r in the lowest byte).
struct GuiVertex
{
    glm::vec2 position;
    std::uint32_t premultipliedRgba = 0;
    glm::vec2 uv;
};

// In window pixels, y from the top.
struct GuiScissor
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;

    friend bool operator==(const GuiScissor&, const GuiScissor&) = default;
};

enum class GuiMeshId : std::uint32_t
{
};

struct GuiDrawCommand
{
    GuiMeshId mesh{};
    glm::vec2 translation{};
    // None draws the vertex colors alone.
    std::optional<TextureSlot> texture;
    std::optional<GuiScissor> scissor;
};

class ENGINE_API GuiDrawList
{
public:
    // Ids count up and are never reused, so a stale id finds nothing.
    [[nodiscard]] GuiMeshId AddMesh(std::vector<GuiVertex> vertices, std::vector<std::uint32_t> indices);
    void ReleaseMesh(GuiMeshId mesh);
    void Draw(const GuiDrawCommand& command);

    // Empty for an id that is not alive.
    [[nodiscard]] std::span<const GuiVertex> Vertices(GuiMeshId mesh) const;
    [[nodiscard]] std::span<const std::uint32_t> Indices(GuiMeshId mesh) const;
    [[nodiscard]] std::span<const GuiDrawCommand> Commands() const;
    void ClearCommands();

private:
    struct Mesh
    {
        std::vector<GuiVertex> vertices;
        std::vector<std::uint32_t> indices;
    };

    std::map<GuiMeshId, Mesh> m_meshes;
    std::vector<GuiDrawCommand> m_commands;
    std::uint32_t m_next = 0;
};
} // namespace Client::Render
