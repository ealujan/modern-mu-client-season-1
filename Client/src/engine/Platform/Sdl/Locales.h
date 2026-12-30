#pragma once

#include "PlatformApi.h"

#include <string>
#include <vector>

namespace Client::Platform::Sdl
{
// The system's languages, the preferred one first, as ISO-639 codes ("es"), without their countries. Empty if SDL does
// not know them. Works before SDL_Init; some systems give one only.
PLATFORM_API std::vector<std::string> PreferredLanguages();
} // namespace Client::Platform::Sdl
