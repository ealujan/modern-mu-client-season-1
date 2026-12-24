#include "Gui/Season1/BatchGeometry.h"

#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiRenderInterface.h"
#include "Gui/GuiTextures.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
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
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr float MaxByte = 255.0f;

Rml::byte ByteOf(float channel)
{
    return static_cast<Rml::byte>(std::lround(channel * MaxByte));
}

// The vertex color as the blend takes it: multiplied by its alpha for Premultiplied, as it is for the others.
Rml::ColourbPremultiplied ColourOf(const Render::Color& color, Render::GuiBlend blend)
{
    if (blend != Render::GuiBlend::Premultiplied)
    {
        return {ByteOf(color.red), ByteOf(color.green), ByteOf(color.blue), ByteOf(color.alpha)};
    }
    return {ByteOf(color.red * color.alpha), ByteOf(color.green * color.alpha), ByteOf(color.blue * color.alpha),
            ByteOf(color.alpha)};
}

// The GUI blend that draws a ported command: its blend, and for Alpha whether its alpha test is on.
Render::GuiBlend GuiBlendOfPortedCommand(const Render::DrawCommand& command)
{
    switch (command.blend)
    {
    case Render::BlendMode::Alpha:
        return command.alphaTest ? Render::GuiBlend::Alpha : Render::GuiBlend::AlphaNoTest;
    case Render::BlendMode::Additive:
        return Render::GuiBlend::Additive;
    case Render::BlendMode::Opaque:
        return Render::GuiBlend::Opaque;
    }
    return Render::GuiBlend::Alpha;
}

bool SameVertex(const Render::SpriteVertex& a, const Render::SpriteVertex& b)
{
    return a.x == b.x && a.y == b.y && a.u == b.u && a.v == b.v && a.color == b.color;
}

bool SameCommand(const Render::DrawCommand& a, const Render::DrawCommand& b)
{
    return a.texture == b.texture && a.blend == b.blend && a.alphaTest == b.alphaTest &&
           a.firstVertex == b.firstVertex && a.vertexCount == b.vertexCount;
}

// The mesh of `vertices`: from the screen's top for Premultiplied, and for the ported 2D's blends the batch's own y,
// negated (a subtraction from the height would round it).
Rml::Mesh MeshOf(std::span<const Render::SpriteVertex> vertices, Core::PixelSize screen, Render::GuiBlend blend)
{
    const auto height = static_cast<float>(screen.height);
    Rml::Mesh mesh;
    mesh.vertices.reserve(vertices.size());
    mesh.indices.reserve(vertices.size());
    for (const Render::SpriteVertex& vertex : vertices)
    {
        mesh.indices.push_back(static_cast<int>(mesh.vertices.size()));
        const float y = Render::UsesSpriteSpace(blend) ? -vertex.y : height - vertex.y;
        mesh.vertices.push_back(Rml::Vertex{{vertex.x, y}, ColourOf(vertex.color, blend), {vertex.u, vertex.v}});
    }
    return mesh;
}

std::vector<Render::Color> ColorsOf(std::span<const Render::SpriteVertex> vertices, Render::GuiBlend blend)
{
    std::vector<Render::Color> colors;
    if (!Render::UsesSpriteSpace(blend))
    {
        return colors;
    }
    colors.reserve(vertices.size());
    for (const Render::SpriteVertex& vertex : vertices)
    {
        colors.push_back(vertex.color);
    }
    return colors;
}

// Each piece's blend on the host's render interface while the element draws, and RmlUi's own after it.
class BlendScope
{
public:
    explicit BlendScope(GuiRenderInterface& render) : m_render(render) {}
    ~BlendScope()
    {
        m_render.SetBlend(Render::GuiBlend::Premultiplied);
    }
    BlendScope(const BlendScope&) = delete;
    BlendScope& operator=(const BlendScope&) = delete;
    BlendScope(BlendScope&&) = delete;
    BlendScope& operator=(BlendScope&&) = delete;

    void Set(Render::GuiBlend blend)
    {
        m_render.SetBlend(blend);
    }

private:
    GuiRenderInterface& m_render;
};
} // namespace

void SetBatchBlend(Render::SpriteBatch& batch, Render::GuiBlend blend)
{
    switch (blend)
    {
    case Render::GuiBlend::Premultiplied:
    case Render::GuiBlend::Alpha:
        batch.SetBlend(Render::BlendMode::Alpha);
        return;
    case Render::GuiBlend::AlphaNoTest:
        batch.SetBlendWithoutAlphaTest();
        return;
    case Render::GuiBlend::Opaque:
        batch.SetBlend(Render::BlendMode::Opaque);
        return;
    case Render::GuiBlend::Additive:
        batch.SetBlend(Render::BlendMode::Additive);
        return;
    }
}

void BatchGeometry::Render(Rml::Element& element, std::span<const Render::SpriteVertex> vertices,
                           std::span<const Render::DrawCommand> commands, const Render::CanvasTransform& window,
                           Render::GuiBlend blend, std::optional<Rml::Texture> texture)
{
    Rml::RenderManager* render = element.GetRenderManager();
    const GuiContext* context = GuiContextOf(element);
    if (render == nullptr || context == nullptr)
    {
        return;
    }
    GuiRenderInterface& host = context->Season1().Render();
    if (!Same(vertices, commands, window.screen, blend))
    {
        Build(*render, host, vertices, commands, window.screen, blend);
    }
    const Rml::Vector2f back(-static_cast<float>(window.offsetX), -static_cast<float>(window.offsetY));
    BlendScope blends(host);
    for (const Piece& piece : m_pieces)
    {
        blends.Set(piece.blend);
        host.ColorsOfNextGeometry(piece.colors);
        piece.geometry.Render(back, texture.value_or(piece.texture));
        host.ColorsDone();
    }
}

bool BatchGeometry::Same(std::span<const Render::SpriteVertex> vertices, std::span<const Render::DrawCommand> commands,
                         Core::PixelSize screen, Render::GuiBlend blend) const
{
    return screen == m_screen && blend == m_blend && std::ranges::equal(vertices, m_vertices, SameVertex) &&
           std::ranges::equal(commands, m_commands, SameCommand);
}

void BatchGeometry::Build(Rml::RenderManager& render, GuiRenderInterface& host,
                          std::span<const Render::SpriteVertex> vertices, std::span<const Render::DrawCommand> commands,
                          Core::PixelSize screen, Render::GuiBlend blend)
{
    m_vertices.assign(vertices.begin(), vertices.end());
    m_commands.assign(commands.begin(), commands.end());
    m_screen = screen;
    m_blend = blend;
    m_pieces.clear();
    for (const Render::DrawCommand& command : m_commands)
    {
        Piece piece;
        if (command.texture.has_value())
        {
            piece.texture = render.LoadTexture(SlotSource(*command.texture));
        }
        const auto own = std::span(m_vertices).subspan(command.firstVertex, command.vertexCount);
        piece.colors = ColorsOf(own, blend);
        host.ColorsOfNextGeometry(piece.colors);
        piece.geometry = render.MakeGeometry(MeshOf(own, screen, blend));
        host.ColorsDone();
        piece.blend = blend == Render::GuiBlend::Premultiplied ? blend : GuiBlendOfPortedCommand(command);
        m_pieces.push_back(std::move(piece));
    }
}
} // namespace Client::Gui
