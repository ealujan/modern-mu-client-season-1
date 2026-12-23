#pragma once

#include "Core/PixelSize.h"
#include "Gui/GuiRenderInterface.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>

#include <optional>
#include <span>
#include <vector>

// What a ported Render::SpriteBatch built, as RmlUi geometry: one piece per command, its triangles in the batch's
// order. With Premultiplied, y is from the screen's top (the batch's is GL's, from the bottom); with a ported blend it
// stays the sprites' own, y up, negated in the draw list (Render::UsesSpriteSpace). The vertices stay in screen pixels:
// each piece is drawn moved back by its window's place, which the host's render interface adds again, so the draw list
// gets the batch's own floats.
//
// An element draws with a Render::GuiBlend (its `mode`, Season1Attributes' BlendOf). With Premultiplied, RmlUi's, the
// colors are multiplied by their alpha and every piece is drawn premultiplied. With another, the ported 2D's, the
// colors are the batch's as they are (in RmlUi's premultiplied colour type, which only carries them) and each piece is
// drawn with its command's blend and alpha test. The ported 2D's pieces are also exact: their colors are the batch's
// floats (GuiRenderInterface::ColorsOfNextGeometry) and their positions the batch's own, y up negated
// (Render::UsesSpriteSpace), so that the GUI draws the same pixels as the batch does.
namespace Client::Gui
{
// The batch state of an element drawn with `blend`: SpriteBatch's call for the ported 2D's blends, and for
// Premultiplied BlendMode::Alpha, as the elements drew before the blends.
void SetBatchBlend(Render::SpriteBatch& batch, Render::GuiBlend blend);

class BatchGeometry
{
public:
    // Rebuilds the pieces if the vertices, the commands, the screen or the blend changed since the last call, then
    // draws them on `window`, the canvas the element's context stands on: each with `texture` if given, else with its
    // command's GUI text slot ("slot:<n>", GuiTextures), else untextured. The host's render interface draws each with
    // its blend, and with Premultiplied again after them.
    void Render(Rml::Element& element, std::span<const Render::SpriteVertex> vertices,
                std::span<const Render::DrawCommand> commands, const Render::CanvasTransform& window,
                Render::GuiBlend blend, std::optional<Rml::Texture> texture = std::nullopt);

private:
    struct Piece
    {
        Rml::Geometry geometry;
        Rml::Texture texture;
        // The batch's own colors for a ported 2D blend, one for each vertex; empty for Premultiplied.
        std::vector<Render::Color> colors;
        Render::GuiBlend blend = Render::GuiBlend::Premultiplied;
    };

    [[nodiscard]] bool Same(std::span<const Render::SpriteVertex> vertices,
                            std::span<const Render::DrawCommand> commands, Core::PixelSize screen,
                            Render::GuiBlend blend) const;
    void Build(Rml::RenderManager& render, GuiRenderInterface& host, std::span<const Render::SpriteVertex> vertices,
               std::span<const Render::DrawCommand> commands, Core::PixelSize screen, Render::GuiBlend blend);

    std::vector<Render::SpriteVertex> m_vertices;
    std::vector<Render::DrawCommand> m_commands;
    Core::PixelSize m_screen{};
    Render::GuiBlend m_blend = Render::GuiBlend::Premultiplied;
    std::vector<Piece> m_pieces;
};
} // namespace Client::Gui
