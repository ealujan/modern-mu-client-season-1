#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float4.hpp>

#include <optional>
#include <vector>

// season1's <mu-glyphs glyphs="..." rect="x y w h" miss-rect="x y w h" src="..." mode="...">: many pieces of one atlas
// in one draw, each as <mu-img shape="pixels"> draws it (0x621b60), where hundreds of <mu-img> would be too slow.
// `glyphs` is ten numbers a glyph, separated by spaces: "left top width height cell miss r g b a", the place in pixels
// of the canvas's area, not scaled, and the color as glColor4f takes it: `tint`, `mu-tint` and `opacity` do not count,
// nor do the element's own place and size. A glyph shows `rect` moved `cell` widths to the right, or with a `miss`
// other than 0 `miss-rect`, both in texels. `src` and `mode` are <mu-img>'s, and art that does not load draws nothing.
// A list that is not whole glyphs is a warning and draws nothing, and so are glyphs without `rect`, `miss-rect` or
// `src`.
namespace Client::Gui
{
class MuGlyphs final : public Rml::Element
{
public:
    explicit MuGlyphs(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    struct Glyph
    {
        float left = 0.0f;
        float top = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
        float cell = 0.0f;
        bool miss = false;
        Render::Color tint{};
    };

    void ReadGlyphs();
    // The first of `rect`, `miss-rect` and `src` that the element does not have, as a document writes it; none with
    // all.
    [[nodiscard]] const char* MissingAttribute() const;
    [[nodiscard]] std::optional<glm::vec4> ReadRect(const char* name) const;

    std::vector<Glyph> m_glyphs;
    // x, y, width and height in texels.
    std::optional<glm::vec4> m_rect;
    std::optional<glm::vec4> m_missRect;
    Rml::Texture m_texture;
    bool m_textureDirty = true;
    bool m_hasSrc = false;
    // `src` was refused (ArtOf): nothing is drawn.
    bool m_artRefused = false;
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
