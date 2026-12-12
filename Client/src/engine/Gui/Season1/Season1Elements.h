#pragma once

// season1's elements as the tags <mu-img>, <mu-text> and <mu-rect> (MuImage.h, MuText.h, MuRect.h): once after each
// Rml::Initialise, before the documents load. Their instancers live as long as the program, past every Rml::Shutdown.
namespace Client::Gui
{
void RegisterSeason1Elements();
} // namespace Client::Gui
