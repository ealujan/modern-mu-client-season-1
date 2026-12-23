#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <cstdint>

// season1's <mu-rect color="r g b a" mode="premultiplied|alpha|alpha-notest|opaque|additive" canvas="..." shape="...">:
// 0x621aa0's untextured rectangle at the element's left, top, width and height in reference units (as <mu-img>'s), in
// glColor4f's color (or the RCSS property `mu-tint`, which wins), built by the ported Render::SpriteBatch.
//
// `shape` takes the bar's arithmetic on that box, its number read exactly (std::from_chars):
// - "fraction-width <fraction>": the width is F32(double(fraction) × width), as 0x5abcd0 draws the experience.
// - "from-bottom <fill>": `fill` units of the box from its bottom up, as 0x5531d0 covers a skill's icon: the top is
//   F32(double(top) + double(height) − double(fill)) and the height is the fill.
//
// `alpha="<number>"` multiplies the colour's alpha, whichever gave the colour: a kind's colour comes from RCSS and a
// blink from the model (the old window list's), as a number.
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
    enum class Shape : std::uint8_t
    {
        Whole,
        FractionWidth,
        FromBottom,
    };

    // A rectangle in reference units.
    struct Box
    {
        float left = 0.0f;
        float top = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
    };

    void ReadShape();
    // The element's box as `shape` takes it.
    [[nodiscard]] Box Shaped(Box box) const;

    Render::Color m_color{};
    // The `alpha` attribute: a number the colour's alpha (its tint's or its own) is multiplied by, read exactly.
    float m_alpha = 1.0f;
    Shape m_shape = Shape::Whole;
    // The shape's fraction or fill.
    float m_shapeValue = 0.0f;
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
