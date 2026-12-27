#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <vector>

// season1's <mu-dots points="x y colour alpha ..." size="w h" colors="r g b a ..." mode="..." canvas="...">: many
// untextured rectangles of one size in one geometry, as that many <mu-rect> (0x621aa0) draw them. Each point is its
// place from the element's left and top in reference units, the number of its colour among `colors` (from 0, four
// numbers each) and what that colour's alpha is multiplied by. A point whose colour is not there is not drawn; numbers
// past the last whole point or colour are ignored. A list of thousands costs one element (the siege's minimap).
namespace Client::Gui
{
class MuDots final : public Rml::Element
{
public:
    explicit MuDots(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    std::vector<float> m_points;
    std::vector<Render::Color> m_colors;
    float m_width = 0.0f;
    float m_height = 0.0f;
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
