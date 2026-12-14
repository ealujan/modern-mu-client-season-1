#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>

// season1's <mu-button src="Data/Interface/b_connect.tga" frame="0" state="normal" label="Conectar" colors="..."
// mode="alpha" tint="r g b a" canvas="...">: a button of the new UI as Ui::Button draws it (0x63c330 and 0x63c710), at
// its element's place and size in the pixels of its canvas's area (a window in GuiUnits::AreaPixels).
//
// - `src`, `mode`, `tint` and `canvas` are <mu-img>'s. The image is frame `frame` of the art, which stacks them, each
//   as tall as the button (Render::ButtonImage).
// - `label` is UTF-8, as <mu-text>'s `text`: OtherFace12, centred in the button's width, cut on both sides when it is
//   wider, at Render::ButtonLabelTop; the text is the colour of `state`. An empty label draws no text.
// - `state` is the kind the game gives the button: normal, presionado, encima, marcado, marcado-presionado,
//   marcado-encima, desactivado or marcado-desactivado. The label is one lower while it is pressed (presionado and
//   marcado-presionado).
// - `colors` are eight dwords in hex, 0xAABBGGRR, in the state names' order; without them, every colour is white.
namespace Client::Gui
{
class GuiContext;

class MuButton final : public Rml::Element
{
public:
    explicit MuButton(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    static constexpr std::size_t StateCount = 8;

    // The button's place and size in the pixels of its canvas's area.
    struct Box
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    void ReadState();
    void ReadColors();
    void DrawImage(const GuiContext& context, const Render::CanvasTransform& canvas, const Box& box,
                   Render::GuiBlend blend);
    void DrawLabel(const GuiContext& context, const Render::CanvasTransform& canvas, const Box& box,
                   Render::GuiBlend blend);
    [[nodiscard]] bool IsPressed() const;

    Rml::Texture m_texture;
    bool m_textureDirty = true;
    bool m_artRefused = false;
    // The state's index in the order of `colors`.
    std::size_t m_state = 0;
    std::array<Render::PackedColor, StateCount> m_colors{};
    // In Windows-1252; none if the attribute is not UTF-8.
    std::optional<std::string> m_label{std::string()};
    Render::Color m_tint{};
    Render::SpriteBatch m_imageBatch;
    BatchGeometry m_imageGeometry;
    Render::SpriteBatch m_labelBatch;
    ElementTextDrawer m_drawer;
    BatchGeometry m_labelGeometry;
};
} // namespace Client::Gui
