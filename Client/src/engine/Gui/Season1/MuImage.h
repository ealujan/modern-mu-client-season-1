#pragma once

#include "Gui/GuiUnits.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/UiImageShape.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/UiImage.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// season1's <mu-img>: an image at its element's place to the fraction of a pixel, as the ported quads draw it.
// RmlUi's <img> snaps its quad to whole pixels, so at 1.6 or 2.25 pixels a reference unit the texture would land a
// fraction away from the ported quad. The place is the document's left and top in dp, its ancestors' added
// (Season1Attributes' Reference), and the size its width and height; Render::SpriteBatch builds the quad, so its
// vertices are the ported drawing's own floats.
//
// - `src`: the art ("Data/Interface/x.jpg", GuiTextures). Art that does not load draws nothing; without `src`, the quad
//   is its color.
// - `rect="x y w h"`: in texels of the texture as RmlUi is told its size (an OZJ's or OZT's power-of-2 buffer); a
//   negative width or height mirrors it. Or `uv="u v du dv"`: 0x621b60's own floats (the far edge u + du in float).
// - `cell="index columns cellWidth cellHeight"`: an atlas's cell, which moves the `rect` (index % columns) × cellWidth
//   texels right and (index / columns) × cellHeight down: 0x5a6140's skill icons are rect="0 0 32 35" cell="<index> 8
//   32 36".
// - `shape`: none for 0x621b60's quad scaled from the reference; "pixels" for the place and size as pixels;
//   "rotated <degrees>" turns it about its center as SpriteBatch::RotatedQuad does, and the RCSS property `mu-grow`
//   draws it that many times its size, which an animation can move without a layout; "orb <missing>" is 0x5a9840's
//   orb, emptied by that fraction from the top: missing × height pixels, so its top comes down by them and its v by
//   them over the texture's buffer height, and its height loses that v, not the pixels, as the original's does;
//   "ui-image fx fy tw th resizedWidth resizedHeight frameTop frameLeft uvHeight" is the front end's Render::UiImage
//   (SpriteBatch::Image), its place and size in its own space, -1 for no frame or no uv height. The numbers read
//   exactly (std::from_chars): "orb nan" is the orb of a maximum of 0. "ui-image" with keywords takes the texture's
//   sides from the art's buffer as RmlUi is told them (without `src`, it is its tint's colour): `scale <fx> <fy>`,
//   `resized-width`, `resized-height` (0x647370 changed the width or height after building it: the right u or the
//   bottom v is the size over the buffer's), `uv-height <h>`, `frame <left> <top>` (0x647260's frame: the piece of the
//   art that starts at that texel) and `screen`, the whole screen of its canvas
//   (a full-screen window's darkening, with canvas="stretch"), whatever the element's place and size.
// - In a window of GuiUnits::AreaPixels, an image without `shape` is the new UI's: "ui-image" with no keywords. Its
//   left, top, width and height are pixels of its canvas's area.
// - `canvas="center grown"`: a Render::Canvas by name (" grown" for ScreenLayout::Grown's) instead of its window's.
// - `tint="r g b a"`: glColor4f's color; without it, image-color and opacity. The RCSS property `mu-tint` wins over
// both.
// - `mode="premultiplied|alpha|alpha-notest|opaque|additive"`: the blend (Season1Attributes' BlendOf). Without it, or
//   premultiplied, RmlUi's: the art and the color multiplied by its alpha, with no alpha test. Another is the ported
//   batch's blend and alpha test (BatchGeometry), drawn on the art as its file has it (GuiTextures' "straight:"
//   source), with the color as it is.
namespace Client::Gui
{
class MuImage final : public Rml::Element
{
public:
    explicit MuImage(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    enum class Shape : std::uint8_t
    {
        Scaled,
        Pixels,
        Rotated,
        Orb,
        UiImage,
    };

    struct Cell
    {
        int index = 0;
        int columns = 1;
        float width = 0.0f;
        float height = 0.0f;
    };

    // 0x621b60's u, v, du and dv.
    struct Uvs
    {
        float u = 0.0f;
        float v = 0.0f;
        float du = 1.0f;
        float dv = 1.0f;
    };

    void ReadUvs();
    void ReadCell();
    void ReadShape();
    void ReadTint();
    [[nodiscard]] Uvs UvsNow() const;
    [[nodiscard]] Render::Color ColorNow();
    // `src`, as the art the blend draws: premultiplied for Premultiplied, straight for the others.
    void LoadTexture(Rml::RenderManager& render, Render::GuiBlend blend);
    // The quad on `canvas` in the batch state of `blend`, its vertices in m_vertices.
    void Build(const Render::CanvasTransform& canvas, glm::vec2 place, glm::vec2 extent, Render::GuiBlend blend,
               Shape shape);
    // `shape`, or the new UI's image for the one without a shape in a window of area pixels.
    [[nodiscard]] Shape ShapeIn(GuiUnits units) const;
    [[nodiscard]] Render::OriginalQuad OrbQuad(glm::vec2 place, glm::vec2 extent, Uvs uvs) const;
    [[nodiscard]] Render::UiImage UiImageAt(glm::vec2 place, glm::vec2 extent, Render::Color color) const;

    Rml::Texture m_texture;
    bool m_textureDirty = true;
    // `src` was refused (ArtOf): nothing is drawn.
    bool m_artRefused = false;
    std::optional<std::array<float, 4>> m_rect;
    std::optional<Uvs> m_uv;
    std::optional<Cell> m_cell;
    Shape m_shape = Shape::Scaled;
    float m_degrees = 0.0f;
    // The orb's fraction missing.
    float m_missing = 0.0f;
    UiImageShape m_ui;
    std::optional<Render::Color> m_tint;
    Render::SpriteBatch m_batch;
    std::vector<Render::SpriteVertex> m_vertices;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
