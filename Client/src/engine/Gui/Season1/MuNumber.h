#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float2.hpp>

#include <optional>

// season1's <mu-number value="<int>" size="<w> <h>" src="..." tint="r g b a" mode="..." canvas="...">: the number as
// Ui::DrawNumber draws it (Render::DrawDigits, 0x6218f0), centered on the element's left and at its top in reference
// units, each digit w × h from `src`'s atlas (the game's is Data/Interface/FontTest.tga). `tint` is glColor4f's color,
// white without it; `src`, `mode` and `canvas` are <mu-img>'s, and art that does not load draws nothing. A `value` that
// is not a whole number or a `size` that is not two numbers is a warning and draws nothing, and so does a number
// without a size.
namespace Client::Gui
{
class MuNumber final : public Rml::Element
{
public:
    explicit MuNumber(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    void ReadValue();
    void ReadSize();

    std::optional<int> m_value;
    // A digit's width and height.
    std::optional<glm::vec2> m_size;
    Render::Color m_tint{};
    Rml::Texture m_texture;
    bool m_textureDirty = true;
    // `src` was refused (ArtOf): nothing is drawn.
    bool m_artRefused = false;
    bool m_hasSrc = false;
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
