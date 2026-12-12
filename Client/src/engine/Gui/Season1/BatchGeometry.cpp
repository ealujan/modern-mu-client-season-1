#include "Gui/Season1/BatchGeometry.h"

#include "Core/PixelSize.h"
#include "Gui/GuiTextures.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <utility>

namespace Client::Gui
{
namespace
{
constexpr float MaxByte = 255.0f;

Rml::byte ByteOf(float channel)
{
    return static_cast<Rml::byte>(std::lround(channel * MaxByte));
}

Rml::ColourbPremultiplied PremultipliedOf(const Render::Color& color)
{
    return {ByteOf(color.red * color.alpha), ByteOf(color.green * color.alpha), ByteOf(color.blue * color.alpha),
            ByteOf(color.alpha)};
}

bool SameVertex(const Render::SpriteVertex& a, const Render::SpriteVertex& b)
{
    return a.x == b.x && a.y == b.y && a.u == b.u && a.v == b.v && a.color == b.color;
}

bool SameCommand(const Render::DrawCommand& a, const Render::DrawCommand& b)
{
    return a.texture == b.texture && a.firstVertex == b.firstVertex && a.vertexCount == b.vertexCount;
}

Rml::Mesh MeshOf(std::span<const Render::SpriteVertex> vertices, Core::PixelSize screen)
{
    const auto height = static_cast<float>(screen.height);
    Rml::Mesh mesh;
    mesh.vertices.reserve(vertices.size());
    mesh.indices.reserve(vertices.size());
    for (const Render::SpriteVertex& vertex : vertices)
    {
        mesh.indices.push_back(static_cast<int>(mesh.vertices.size()));
        mesh.vertices.push_back(
            Rml::Vertex{{vertex.x, height - vertex.y}, PremultipliedOf(vertex.color), {vertex.u, vertex.v}});
    }
    return mesh;
}
} // namespace

void BatchGeometry::Render(Rml::Element& element, std::span<const Render::SpriteVertex> vertices,
                           std::span<const Render::DrawCommand> commands, const Render::CanvasTransform& window,
                           std::optional<Rml::Texture> texture)
{
    Rml::RenderManager* render = element.GetRenderManager();
    if (render == nullptr)
    {
        return;
    }
    if (!Same(vertices, commands, window.screen))
    {
        Build(*render, vertices, commands, window.screen);
    }
    const Rml::Vector2f back(-static_cast<float>(window.offsetX), -static_cast<float>(window.offsetY));
    for (const Piece& piece : m_pieces)
    {
        piece.geometry.Render(back, texture.value_or(piece.texture));
    }
}

bool BatchGeometry::Same(std::span<const Render::SpriteVertex> vertices, std::span<const Render::DrawCommand> commands,
                         Core::PixelSize screen) const
{
    return screen == m_screen && std::ranges::equal(vertices, m_vertices, SameVertex) &&
           std::ranges::equal(commands, m_commands, SameCommand);
}

void BatchGeometry::Build(Rml::RenderManager& render, std::span<const Render::SpriteVertex> vertices,
                          std::span<const Render::DrawCommand> commands, Core::PixelSize screen)
{
    m_vertices.assign(vertices.begin(), vertices.end());
    m_commands.assign(commands.begin(), commands.end());
    m_screen = screen;
    m_pieces.clear();
    for (const Render::DrawCommand& command : m_commands)
    {
        Piece piece;
        if (command.texture.has_value())
        {
            piece.texture = render.LoadTexture(SlotSource(*command.texture));
        }
        piece.geometry = render.MakeGeometry(
            MeshOf(std::span(m_vertices).subspan(command.firstVertex, command.vertexCount), screen));
        m_pieces.push_back(std::move(piece));
    }
}
} // namespace Client::Gui
