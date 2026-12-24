#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

// season1's <mu-rect color="r g b a" mode="premultiplied|alpha|alpha-notest|opaque|additive" canvas="...">: 0x621aa0's
// untextured rectangle at the element's left, top, width and height in reference units (as <mu-img>'s), in glColor4f's
// color, built by the ported Render::SpriteBatch.
//
// Without `mode`, or premultiplied, the color is multiplied by its alpha and drawn as RmlUi draws. Another mode is the
// batch's blend (BatchGeometry), with the color as it is; 0x621aa0 turns the alpha test off, so "alpha" draws as
// "alpha-notest", as in the original.
namespace Client::Gui
{
class MuRect final : public Rml::Element
{
public:
    explicit MuRect(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    Render::Color m_color{};
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
