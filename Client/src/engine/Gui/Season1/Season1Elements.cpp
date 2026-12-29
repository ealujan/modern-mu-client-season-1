#include "Gui/Season1/Season1Elements.h"

#include "Gui/Season1/MuButton.h"
#include "Gui/Season1/MuDots.h"
#include "Gui/Season1/MuEdit.h"
#include "Gui/Season1/MuFrame.h"
#include "Gui/Season1/MuGlyphs.h"
#include "Gui/Season1/MuHelp.h"
#include "Gui/Season1/MuImage.h"
#include "Gui/Season1/MuLabels.h"
#include "Gui/Season1/MuNames.h"
#include "Gui/Season1/MuNumber.h"
#include "Gui/Season1/MuRect.h"
#include "Gui/Season1/MuText.h"
#include "Gui/Season1/Season1Attributes.h"

#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>

namespace Client::Gui
{
void RegisterSeason1Elements()
{
    static Rml::ElementInstancerGeneric<MuImage> images;
    static Rml::ElementInstancerGeneric<MuText> texts;
    static Rml::ElementInstancerGeneric<MuRect> rects;
    static Rml::ElementInstancerGeneric<MuNumber> numbers;
    static Rml::ElementInstancerGeneric<MuHelp> helps;
    static Rml::ElementInstancerGeneric<MuButton> buttons;
    static Rml::ElementInstancerGeneric<MuEdit> edits;
    static Rml::ElementInstancerGeneric<MuFrame> frames;
    static Rml::ElementInstancerGeneric<MuLabels> labels;
    static Rml::ElementInstancerGeneric<MuNames> names;
    static Rml::ElementInstancerGeneric<MuGlyphs> glyphs;
    static Rml::ElementInstancerGeneric<MuDots> dots;
    Rml::Factory::RegisterElementInstancer("mu-img", &images);
    Rml::Factory::RegisterElementInstancer("mu-text", &texts);
    Rml::Factory::RegisterElementInstancer("mu-rect", &rects);
    Rml::Factory::RegisterElementInstancer("mu-number", &numbers);
    Rml::Factory::RegisterElementInstancer("mu-help", &helps);
    Rml::Factory::RegisterElementInstancer("mu-button", &buttons);
    Rml::Factory::RegisterElementInstancer("mu-edit", &edits);
    Rml::Factory::RegisterElementInstancer("mu-frame", &frames);
    Rml::Factory::RegisterElementInstancer("mu-labels", &labels);
    Rml::Factory::RegisterElementInstancer("mu-names", &names);
    Rml::Factory::RegisterElementInstancer("mu-glyphs", &glyphs);
    Rml::Factory::RegisterElementInstancer("mu-dots", &dots);
    RegisterLetterSizeProperty();
    RegisterTintProperty();
    RegisterGrowthProperty();
    RegisterTextColorProperties();
}
} // namespace Client::Gui
