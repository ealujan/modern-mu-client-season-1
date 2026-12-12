#pragma once

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>

#include <optional>
#include <span>
#include <vector>

// What a ported Render::SpriteBatch built, as RmlUi geometry: one piece per command, its triangles in the batch's order
// with y from the screen's top (the batch's is GL's, from the bottom) and their colors multiplied by their alpha. The
// vertices stay in screen pixels: each piece is drawn moved back by its window's place, which the host's render
// interface adds again, so the draw list gets the batch's own floats.
namespace Client::Gui
{
class BatchGeometry
{
public:
    // Rebuilds the pieces if the vertices, the commands or the screen changed since the last call, then draws them on
    // `window`, the canvas the element's context stands on: each with `texture` if given, else with its command's GUI
    // text slot ("slot:<n>", GuiTextures), else untextured.
    void Render(Rml::Element& element, std::span<const Render::SpriteVertex> vertices,
                std::span<const Render::DrawCommand> commands, const Render::CanvasTransform& window,
                std::optional<Rml::Texture> texture = std::nullopt);

private:
    struct Piece
    {
        Rml::Geometry geometry;
        Rml::Texture texture;
    };

    [[nodiscard]] bool Same(std::span<const Render::SpriteVertex> vertices,
                            std::span<const Render::DrawCommand> commands, Core::PixelSize screen) const;
    void Build(Rml::RenderManager& render, std::span<const Render::SpriteVertex> vertices,
               std::span<const Render::DrawCommand> commands, Core::PixelSize screen);

    std::vector<Render::SpriteVertex> m_vertices;
    std::vector<Render::DrawCommand> m_commands;
    Core::PixelSize m_screen{};
    std::vector<Piece> m_pieces;
};
} // namespace Client::Gui
