#pragma once

#include "Gui/SkinFiles.h"

#include <span>

// The skins inside the executable of a build with MU_SKIN_FOLDER off: season1's files and its chosen skin's. The target
// that calls mu_embed_skins (cmake/EmbedSkins.cmake) gets the generated source that defines it; no other has it.
namespace Client::Gui
{
[[nodiscard]] std::span<const EmbeddedFile> EmbeddedSkins();
} // namespace Client::Gui
