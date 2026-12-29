#pragma once

#include "Gui/GuiContext.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <optional>
#include <string>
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

// Whether `name` is among the attributes OnAttributeChange gives.
[[nodiscard]] bool Changed(const Rml::ElementAttributes& changed, const char* name);

// The numbers of a list separated by spaces, up to the first that does not read. Each reads as std::from_chars reads a
// float: exactly, and "nan" is NaN.
[[nodiscard]] std::vector<float> NumbersOf(std::string_view text);

// The finite number that the element's attribute `name` is; `missing` without the attribute, and with a warning for a
// text that is not one number and nothing more.
[[nodiscard]] float NumberOf(const Rml::Element& element, const char* name, float missing);

// The same for a share, which is above 0.
[[nodiscard]] float ShareOf(const Rml::Element& element, const char* name, float missing);

// The one number after `name` and a space ("rotated 30" after "rotated"); none if `text` is not that.
[[nodiscard]] std::optional<float> NumberAfter(std::string_view text, std::string_view name);

// A text attribute's UTF-8, as RmlUi reads documents, in the game's Windows-1252, encoded as XP does
// (Core::EncodeWindows1252Xp): a letter the code page does not have is a '?' and a warning. None, with a warning, for a
// text that is not UTF-8.
[[nodiscard]] std::optional<std::string> Windows1252Of(const Rml::Element& element, const Rml::String& utf8);

// The element's `src` as the art `blend` draws (GuiTextures): premultiplied for Premultiplied, straight for the
// others. An empty texture without `src`; none at all, with a warning, for a `src` with the straight: prefix, which
// the element refuses: it draws nothing, as for art that did not load.
[[nodiscard]] std::optional<Rml::Texture> ArtOf(const Rml::Element& element, Rml::RenderManager& render,
                                                Render::GuiBlend blend);

// Whether art loaded: RmlUi loads it the first time it is asked, and a load that failed has no size.
[[nodiscard]] bool HasSize(const Rml::Texture& texture);

// A value the element cannot read, in RmlUi's log (the game's): "<tag> <name>="<value>": <expected>".
void WarnAboutAttribute(const Rml::Element& element, std::string_view name, std::string_view value,
                        std::string_view expected);

// The font a `font` attribute names ("normal", "bold", "bigbold", "other12", "credits"); none for another name.
[[nodiscard]] std::optional<Render::Text::FontKind> FontNamed(std::string_view name);

// "r g b a" as glColor4f takes them; a missing alpha is 1, and no text is white.
[[nodiscard]] Render::Color ColorOf(std::string_view text);

// A color attribute: the 0xAABBGGRR dword in hex (Render::PackedColor), without a prefix. None for text that is not.
[[nodiscard]] std::optional<Render::PackedColor> PackedColorOf(std::string_view hex);

// The RCSS property `mu-tint: <colour>` or `mu-tint: r g b [a]` (not inherited), which a skin gives a kind
// (`[mark=rechazada] { mu-tint: ...; }`). The colour is bytes (#rrggbbaa); the floats are glColor4f's, read exactly,
// for a colour no byte holds (0.7 is between 178 and 179 over 255). When set, it is the colour of a mu-img, mu-rect or
// mu-text, over its `tint` or `color` attribute. Registers it with RmlUi, which gives it its id again after each
// Initialise. The floats are stored with RmlUi's `Unit::UNKNOWN` (its "no value" sentinel) and a VECTOR4 value, so a
// floats tint cannot be animated or transitioned; a skin changes it by the kind's rule, not over time.
void RegisterTintProperty();

// The RCSS property `mu-grow: <times>` (not inherited, 1 by default): how many times its size a rotated mu-img is
// drawn, about its center. The element's box stays, so an animation of it costs no layout, as one of width and height
// would in every frame. Registers it with RmlUi, which gives it its id again after each Initialise.
void RegisterGrowthProperty();

// The RCSS properties `mu-text-color: <colour>` and `mu-background: <colour>` (not inherited), which a skin gives a
// kind of text (`[kind=sumado] { mu-text-color: #ff9664ff; }`). The colour is bytes (#rrggbbaa), packed as the game
// packs them (Render::PackedColor, 0xAABBGGRR). When set, they win over a mu-text's `text-color` and `background`
// attributes, as `mu-tint` does for the tint. Registers them with RmlUi, which gives them their ids again after each
// Initialise.
void RegisterTextColorProperties();

// The element's mu-text-color and mu-background; none when no rule sets them.
[[nodiscard]] std::optional<Render::PackedColor> TextColorOf(Rml::Element& element);
[[nodiscard]] std::optional<Render::PackedColor> BackgroundOf(Rml::Element& element);

// Whether `changed` holds either of those properties.
[[nodiscard]] bool ChangesTextColors(const Rml::PropertyIdSet& changed);

// An RmlUi colour as glColor4f's floats, each byte over 255.
[[nodiscard]] Render::Color ColorOfBytes(const Rml::Colourb& color);

// The element's mu-tint as glColor4f's floats (each byte over 255); none when no rule sets it.
[[nodiscard]] std::optional<Render::Color> TintOf(Rml::Element& element);

// The element's mu-grow.
[[nodiscard]] float GrowthOf(Rml::Element& element);

// The element's `mode="premultiplied|alpha|alpha-notest|opaque|additive"`: the blend it draws with. Without one,
// Premultiplied, RmlUi's. Another value is a warning, once for each tag and mode, and is Premultiplied.
[[nodiscard]] Render::GuiBlend BlendOf(const Rml::Element& element, Season1Services& season1);
} // namespace Client::Gui
