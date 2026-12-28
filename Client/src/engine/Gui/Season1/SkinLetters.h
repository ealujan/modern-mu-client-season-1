#pragma once

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/TextShapingContext.h>
#include <RmlUi/Core/Types.h>

// A skin's own letters, which RmlUi's font engine measures and draws, for the elements that place each text themselves
// (<mu-names>, <mu-edit letters>).
namespace Client::Gui
{
// The element's font-family, as Rml::ComputedValues::font_family gives it, which RmlUi's DLL does not export.
[[nodiscard]] Rml::String SkinFamilyOf(Rml::Element& element);

// How the skins' letters are shaped: with no language, for they are Latin ones.
[[nodiscard]] Rml::TextShapingContext SkinShaping();
} // namespace Client::Gui
