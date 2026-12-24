#pragma once

#include "Gui/SkinFiles.h"

#include <span>

// The skins inside the executable of a build with MU_SKIN_FOLDER off: season1's files and its chosen skin's. The target
// that calls mu_embed_skins (cmake/EmbedSkins.cmake) gets the generated source that defines it; no other has it, so
// only Main's own code (src/app/Main/) asks for them.
namespace Client::Main
{
[[nodiscard]] std::span<const Gui::EmbeddedFile> EmbeddedSkins();
} // namespace Client::Main
