#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <optional>
#include <string>

// season1's <mu-help text="..." mode="premultiplied|alpha|alpha-notest|opaque|additive" canvas="...">: the help that
// shows on hover as Ui::DrawHelp draws it (0x554340), at the element's left and top in reference units, rounded to
// whole units as <mu-text>'s: Render::DrawHelpBox's frame and background for the text's size in the normal font,
// measured through the season1 text drawer, then the text in white on a transparent background. `text` is UTF-8 and
// is drawn in Windows-1252, as <mu-text>'s; `canvas` is <mu-img>'s.
//
// The box sets its own blend, so `mode` only says how the pieces are drawn. Without it, or premultiplied, as RmlUi
// draws. With another, each with the blend Ui::DrawHelp leaves in the batch, BlendMode::Alpha without the alpha test
// (0x621aa0 turns it off), and the text from the straight cache.
namespace Client::Gui
{
class MuHelp final : public Rml::Element
{
public:
    explicit MuHelp(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    // The box and the text at (x, y) of the reference.
    void Draw(Render::Frame::TextCacheDrawer& drawer, int x, int y);

    // In Windows-1252; none if the attribute is not UTF-8.
    std::optional<std::string> m_text{std::string()};
    Render::SpriteBatch m_batch;
    ElementTextDrawer m_drawer;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
