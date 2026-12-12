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

#include <optional>
#include <string>

// season1's <mu-text text="..." font="normal|bold|bigbold|other12|credits" text-color="ffffffff"
// background="00000000" mode="alpha|alpha-notest" tint="r g b a" canvas="...">: a text as 0x554180 draws it. The
// game's one-bit fonts rasterize it whole into 256 × 32 boxes (Render::Text::TextCache, in the GUI text slots), and
// TextPieces places them at the element's left and top in reference units, rounded to whole units, as
// Render::Frame::TextCacheDrawer draws on the element's canvas (at its drawn size on a grown one). The colors are
// 0xAABBGGRR dwords in hex (Render::PackedColor); `tint` is glColor4f's, which multiplies the boxes; `canvas` as
// <mu-img>'s.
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
    [[nodiscard]] Render::Frame::TextCacheDrawer& Drawer(Render::Text::TextCache& cache, Core::Log& log);

    std::string m_text;
    Render::Text::TextStyle m_style;
    Render::Color m_tint{};
    Render::SpriteBatch m_batch;
    // Made with the host's cache the first time there is one: the cache lives as long as the host.
    std::optional<Render::Frame::TextCacheDrawer> m_drawer;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
