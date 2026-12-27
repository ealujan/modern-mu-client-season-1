#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <string>
#include <vector>

// season1's <mu-labels labels="..." mode="..." cache="labels" text-color="..." background="..." canvas="...">: many
// texts in one element, each as <mu-text> draws it at its left and top (mu-text with no align or box, in the game's
// letters: `mu-letter-size` is not read), where hundreds of <mu-text> would be too slow. `labels` is one line a text,
// five fields apart by tabs: "kind font left top text", the place in reference units from the element's own left and
// top, the font as <mu-text>'s and the text in UTF-8, without tabs or line ends. A text takes the `mu-tint`,
// `mu-text-color` and `mu-background` of the element's child whose `kind` attribute is its kind, so a style sheet
// colors each kind; without them, a white tint and the element's `text-color` and `background`, as <mu-text> reads
// them. A list with a line that is not a label is a warning and draws nothing.
namespace Client::Gui
{
class MuLabels final : public Rml::Element
{
public:
    explicit MuLabels(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    struct Label
    {
        std::string kind;
        Render::Text::FontKind font = Render::Text::FontKind::Normal;
        float left = 0.0f;
        float top = 0.0f;
        // In Windows-1252.
        std::string text;
    };

    void ReadLabels();
    void ReadColors();
    void ReadCache();

    std::vector<Label> m_labels;
    // The element's `text-color` and `background`, and whether it has the labels' cache: read once, and warned once.
    Render::Text::TextColors m_colors;
    bool m_ownCache = false;
    Render::SpriteBatch m_batch;
    ElementTextDrawer m_drawer;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
