#pragma once

#include "Data/Textures/Sampling.h"
#include "GameApi.h"

#include <optional>
#include <string_view>

// How the original samples a file of the Data folder, from the game's texture sets (TextureSets.h): the filter and the
// wrap its loader was given. The GUI loads the art a document names with these (Gui::GuiServices::artSampling), so a
// document draws it as the ported drawing did.
namespace Client::Assets
{
// The sampling of `dataPath`, a path under the Data folder with either slash and any case ("Interface/im1_1.jpg"), in
// the first set that names it; none for art no set names.
[[nodiscard]] GAME_API std::optional<Data::Textures::Sampling> SamplingOfArt(std::string_view dataPath);
} // namespace Client::Assets
