#pragma once

#include "App/FontFiles.h"

namespace Client::Main
{
// SDL's system font search where there is a system font list (Windows); elsewhere none, and App::ChooseFontFiles'
// error says the client does not look the face up.
[[nodiscard]] App::SystemFontSearch PlatformFontSearch();
} // namespace Client::Main
