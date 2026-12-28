#pragma once

#include "Render/Text/FontSet.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <optional>
#include <string>
#include <vector>

// The texts of a `labels` attribute (<mu-labels>, <mu-names>): one line a text, five fields apart by tabs, "kind font
// left top text", with the place in reference units and the font by its name (Season1Attributes' FontNamed).
namespace Client::Gui
{
struct ListedLabel
{
    std::string kind;
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    float left = 0.0f;
    float top = 0.0f;
    // In UTF-8.
    Rml::String text;
};

// None, with a warning, for a list with a line that is not a label.
[[nodiscard]] std::optional<std::vector<ListedLabel>> LabelsOf(const Rml::Element& element);
} // namespace Client::Gui
