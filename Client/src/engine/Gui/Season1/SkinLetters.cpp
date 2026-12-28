#include "Gui/Season1/SkinLetters.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/TextShapingContext.h>
#include <RmlUi/Core/Types.h>

namespace Client::Gui
{
Rml::String SkinFamilyOf(Rml::Element& element)
{
    const Rml::Property* family = element.GetProperty(Rml::PropertyId::FontFamily);
    return family != nullptr ? Rml::StringUtilities::ToLower(family->Get<Rml::String>()) : Rml::String();
}

Rml::TextShapingContext SkinShaping()
{
    static const Rml::String NoLanguage;
    return Rml::TextShapingContext{NoLanguage};
}
} // namespace Client::Gui
