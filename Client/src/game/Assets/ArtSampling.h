#pragma once

#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "GameApi.h"

#include <optional>
#include <span>
#include <string_view>

// How the original samples a file of the Data folder, from the game's texture sets (TextureSets.h): the filter and the
// wrap its loader was given. The GUI loads the art a document names with these (Gui::GuiServices::artSampling), so a
// document draws it as the ported drawing did.
namespace Client::Assets
{
// Every set SamplingOfArt consults, in the order it does; a set added to the game's texture sets goes in this list (in
// ArtSampling.cpp) and nowhere else.
[[nodiscard]] GAME_API std::span<const std::span<const Data::Textures::TextureSetEntry>> ArtSamplingSets();

// Whether two paths name the same file, as Windows does: no difference of case or of slash.
[[nodiscard]] GAME_API bool SameArtPath(std::string_view left, std::string_view right);

// The sampling of `dataPath`, a path under the Data folder with either slash and any case ("Interface/im1_1.jpg"), in
// the first set that names it; none for art no set names.
[[nodiscard]] GAME_API std::optional<Data::Textures::Sampling> SamplingOfArt(std::string_view dataPath);
} // namespace Client::Assets
