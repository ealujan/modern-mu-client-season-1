#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

// season1's <mu-frame edge="r g b a" fill="r g b a" mode="..." canvas="...">: the frame of a tooltip's box as
// Render::DrawTooltipFrame draws it (0x5af1f5), at the element's left and top in reference units, rounded to whole
// units as <mu-help>'s, and of its exact width and height. Without `edge` and `fill`, the original's black and 0.8
// black; `canvas` is <mu-img>'s.
namespace Client::Gui
{
class MuFrame final : public Rml::Element
{
public:
    explicit MuFrame(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    Render::Color m_edge{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f};
    Render::Color m_fill{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 0.8f};
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
