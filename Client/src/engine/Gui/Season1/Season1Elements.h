#pragma once

// season1's elements as the tags <mu-img>, <mu-text>, <mu-rect>, <mu-number>, <mu-help>, <mu-labels> and <mu-glyphs>
// (MuImage.h, MuText.h, MuRect.h, MuNumber.h, MuHelp.h, MuLabels.h, MuGlyphs.h), the other skins' <mu-names>
// (MuNames.h), mu-text's property mu-letter-size and the property mu-tint of the three that draw a color
// (Season1Attributes.h): once after each Rml::Initialise, before the documents load. Their instancers live as long as
// the program, past every Rml::Shutdown.
namespace Client::Gui
{
void RegisterSeason1Elements();
} // namespace Client::Gui
