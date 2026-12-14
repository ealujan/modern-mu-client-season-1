#pragma once

#include "Gui/GuiContext.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>

#include <string_view>
#include <vector>

// What the season1 elements read from their documents: places in dp, which are the 640 × 480 reference's units on the
// canvas, canvases by name, and colors as glColor4f's floats.
namespace Client::Gui
{
// An element's left or top (PropertyId::Left or Top) in reference units: its own plus, with `withAncestors`, every
// ancestor's up to the document, added in float as the ported adds a place. Width and height: the element's own
// (withAncestors false). A length in another unit is not the reference's and counts 0.
[[nodiscard]] float Reference(Rml::Element& element, Rml::PropertyId id, bool withAncestors = true);

// The canvas the element's `canvas` attribute names on its window's screen ("left", "hud-top"...; with " grown",
// ScreenLayout::Grown's), or its window's. An unknown name is a warning, and its window's.
[[nodiscard]] Render::CanvasTransform CanvasOf(const Rml::Element& element, const GuiContext& context);

// The numbers of a list separated by spaces, up to the first that does not read.
[[nodiscard]] std::vector<float> NumbersOf(std::string_view text);

// A value the element cannot read, in RmlUi's log (the game's): "<tag> <name>="<value>": <expected>".
void WarnAboutAttribute(const Rml::Element& element, std::string_view name, std::string_view value,
                        std::string_view expected);

// "r g b a" as glColor4f takes them; a missing alpha is 1, and no text is white.
[[nodiscard]] Render::Color ColorOf(std::string_view text);

// The element's `mode="premultiplied|alpha|alpha-notest|opaque|additive"`: the blend it draws with. Without one,
// Premultiplied, RmlUi's. Another value is a warning, once for each tag and mode, and is Premultiplied.
[[nodiscard]] Render::GuiBlend BlendOf(const Rml::Element& element, Season1Services& season1);
} // namespace Client::Gui
