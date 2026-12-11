#pragma once

#include "Render/CanvasTransform.h"

#include <RmlUi/Core/Element.h>

#include <array>
#include <optional>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/Rectangle.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

// Spike (never merged): <mu-img src="..." rect="x y w h">, an <img> that draws where its layout puts it, to the
// fraction of a pixel. RmlUi's <img> snaps its quad to whole pixels (Geometry::Render rounds the translation and the
// box's rounded size): at 1.6 or 2.25 pixels a reference unit the texture then lands a fraction of a pixel away from
// the ported quad, and GL_LINEAR samples other colors. This element keeps the layout's exact corner and size, as the
// ported quads do, so the same pixels come out. Its size comes from width and height; `rect` is in texels of the
// texture as RmlUi reports it (for a game slot, its power-of-2 buffer), negative to mirror; or `uv="u v du dv"`, the
// ported quad's own floats (0x621b60's u, v, du and dv, the far edge u + du in float); image-color or `tint` tints it.
// `shape="pixels"` takes the place and size as pixels (a quad without scaling); `shape="rotated <degrees>"` turns it
// around its center as SpriteBatch::RotatedQuad does; `shape="ui-image fx fy tw th resizedWidth resizedHeight frameTop
// frameLeft uvHeight"` is the front end's Render::UiImage (SpriteBatch::Image), its place and size in its own space
// (-1 for no frame or no uv height). `canvas="center grown"` (a Render::Canvas name, and ScreenLayout::Grown's with
// " grown") puts it on that canvas instead of the layer's.
namespace Client::App::Spike
{
class MuImage final : public Rml::Element
{
public:
    explicit MuImage(const Rml::String& name);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;
    void OnPropertyChange(const Rml::PropertyIdSet& changed) override;

private:
    void ReadRect();
    void ReadShape();
    [[nodiscard]] Rml::Mesh MeshOf(const Render::CanvasTransform& canvas, Rml::Vector2f place, Rml::Vector2f extent,
                                   Rml::Vector2f topLeft, Rml::Vector2f bottomRight,
                                   Rml::ColourbPremultiplied colour) const;

    Rml::Texture m_texture;
    bool m_textureDirty = true;
    bool m_tinted = false;
    Rml::Rectanglef m_rect;
    bool m_hasRect = false;
    bool m_pixels = false;
    std::optional<float> m_degrees;
    // The shape "ui-image": its fx, fy, texture sizes, resized sides, frame and uv height.
    std::optional<std::array<float, 9>> m_uiImage;
    // u, v, du and dv.
    std::array<float, 4> m_uv{};
    bool m_hasUv = false;
    Rml::Geometry m_geometry;
    bool m_geometryDirty = true;
    Rml::Vector2f m_builtPlace;
    Rml::Vector2f m_builtExtent;
    Render::CanvasTransform m_builtCanvas;
};

// The canvas the documents stand on (the spike's Follow sets it when the window changes size).
void SetMuCanvas(const Render::CanvasTransform& canvas);
[[nodiscard]] const Render::CanvasTransform& Canvas();
// The canvas an element names (its `canvas` attribute) on the layer canvas's screen, or the layer's.
[[nodiscard]] Render::CanvasTransform CanvasOf(const Rml::Element& element);

// An element's left or top (PropertyId::Left or Top) in reference units, the dp the document writes: its own plus, with
// `withAncestors`, every ancestor's up to the document. Width and height: the element's own (withAncestors false).
[[nodiscard]] float Reference(Rml::Element& element, Rml::PropertyId id, bool withAncestors = true);

// Registers <mu-img> with RmlUi's factory: once, after Rml::Initialise and before the documents load.
void RegisterMuImage();
} // namespace Client::App::Spike
