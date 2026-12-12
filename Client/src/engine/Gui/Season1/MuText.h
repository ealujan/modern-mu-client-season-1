#pragma once

#include "Core/Log.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <cstdint>
#include <optional>
#include <string>

// season1's <mu-text text="..." font="normal|bold|bigbold|other12|credits" text-color="ffffffff"
// background="00000000" mode="alpha|alpha-notest" tint="r g b a" canvas="..." align="left|center" box="<columns>">: a
// text as 0x554180 draws it. The game's one-bit fonts rasterize it whole into 256 × 32 boxes (Render::Text::TextCache,
// in the GUI text slots), and TextPieces places them at the element's left and top in reference units, rounded to whole
// units, as Render::Frame::TextCacheDrawer draws on the element's canvas (at its drawn size on a grown one). The colors
// are 0xAABBGGRR dwords in hex (Render::PackedColor); `tint` is glColor4f's, which multiplies the boxes; `canvas` as
// <mu-img>'s.
//
// - `text` is UTF-8, as RmlUi reads documents, and the fonts draw the game's Windows-1252 bytes, encoded as XP does
//   (Core::EncodeWindows1252Xp): a letter the code page does not have is a '?' and a warning; a text that is not UTF-8
//   is a warning and draws nothing.
// - `align="center"`: 0x623690's text centered at its left (Render::Text::CenteredAt on the canvas's area).
// - `box="<columns>"`: 0x467060's mode 2, centered in a box of that many reference columns from its left, which
//   Render::PixelsFromReferenceX brings to the area's pixels as 0x554180's callers do; Render::Text::CenterInBox places
//   it, and the background covers the whole box. It wins over `align`.
// Both measure through the drawer, which on a grown canvas shrinks the measure to the area's size, as the ported
// windows lay their texts out.
//
// The GUI's draw list has one blend, premultiplied alpha with no alpha test, until it gets a blend field (the bar's
// plan): "alpha" is drawn without the ported alpha test, and "alpha-notest" is a warning, once, drawn as alpha.
namespace Client::Gui
{
class MuText final : public Rml::Element
{
public:
    explicit MuText(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    void ReadStyle();
    void ReadAlign();
    void ReadBox();
    [[nodiscard]] Render::Frame::TextCacheDrawer& Drawer(Render::Text::TextCache& cache, Core::Log& log);
    // The text at (x, y) of the reference, as `align` and `box` place it.
    void DrawPlaced(Render::Frame::TextCacheDrawer& drawer, int x, int y);

    // In Windows-1252; none if the attribute is not UTF-8.
    std::optional<std::string> m_text{std::string()};
    Render::Text::TextStyle m_style;
    bool m_centered = false;
    // Reference columns; 0 for no box.
    std::uint32_t m_box = 0;
    Render::Color m_tint{};
    Render::SpriteBatch m_batch;
    // Made with the host's cache the first time there is one: the cache lives as long as the host.
    std::optional<Render::Frame::TextCacheDrawer> m_drawer;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
