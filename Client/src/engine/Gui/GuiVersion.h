#pragma once

#include "EngineApi.h"

#include <string>

// The only RmlUi header of the client is in src/engine/Gui/ (ADR 0036); this is what the rest may ask of the library.
namespace Client::Gui
{
// The version of the RmlUi the client was built with, as "major.minor.patch".
[[nodiscard]] ENGINE_API std::string RmlUiVersion();
} // namespace Client::Gui
