#include "Gui/Season1/Season1Elements.h"

#include "Gui/Season1/MuImage.h"
#include "Gui/Season1/MuRect.h"
#include "Gui/Season1/MuText.h"

#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/StyleSheetSpecification.h>

#include <string>

namespace Client::Gui
{
void RegisterSeason1Elements()
{
    static Rml::ElementInstancerGeneric<MuImage> images;
    static Rml::ElementInstancerGeneric<MuText> texts;
    static Rml::ElementInstancerGeneric<MuRect> rects;
    Rml::Factory::RegisterElementInstancer("mu-img", &images);
    Rml::Factory::RegisterElementInstancer("mu-text", &texts);
    Rml::Factory::RegisterElementInstancer("mu-rect", &rects);
    // Inherited, so a document sizes the letters of a whole window, or of a part of it, with one rule.
    Rml::StyleSheetSpecification::RegisterProperty(std::string(LetterSizeProperty), "0", true).AddParser("number");
}
} // namespace Client::Gui
