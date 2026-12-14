#pragma once

// season1's elements as the tags <mu-img>, <mu-text>, <mu-rect>, <mu-number> and <mu-help> (MuImage.h, MuText.h,
// MuRect.h, MuNumber.h, MuHelp.h), and mu-text's property mu-letter-size: once after each Rml::Initialise, before the
// documents load. Their instancers live as long as the program, past every Rml::Shutdown.
namespace Client::Gui
{
void RegisterSeason1Elements();
} // namespace Client::Gui
