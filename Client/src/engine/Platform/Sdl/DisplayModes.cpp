#include "Platform/Sdl/DisplayModes.h"

#include "Platform/Resolution.h"
#include "Core/Expected.h"
#include "Platform/Sdl/SdlContext.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace Client::Platform::Sdl
{
Core::Expected<std::vector<Resolution>, std::string> MonitorResolutions(const SdlContext& /*sdl*/)
{
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    if (display == 0)
    {
        return Core::Unexpected(std::string("no hay monitor principal: ") + SDL_GetError());
    }
    std::vector<Resolution> resolutions;
    if (const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display); desktop != nullptr)
    {
        resolutions.push_back({desktop->w, desktop->h});
    }
    int count = 0;
    // One allocation, freed with SDL_free.
    const std::unique_ptr<SDL_DisplayMode*, decltype(&SDL_free)> modes(SDL_GetFullscreenDisplayModes(display, &count),
                                                                       &SDL_free);
    if (modes)
    {
        resolutions.reserve(resolutions.size() + static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            const SDL_DisplayMode* mode = modes.get()[i];
            if (mode != nullptr)
            {
                resolutions.push_back({mode->w, mode->h});
            }
        }
    }
    if (resolutions.empty())
    {
        return Core::Unexpected(std::string("no se leyeron los modos del monitor: ") + SDL_GetError());
    }
    return resolutions;
}

Core::Expected<Resolution, std::string> DesktopResolution(const SdlContext& /*sdl*/)
{
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    const SDL_DisplayMode* desktop = display == 0 ? nullptr : SDL_GetDesktopDisplayMode(display);
    if (desktop == nullptr)
    {
        return Core::Unexpected(std::string("the desktop's mode is not known: ") + SDL_GetError());
    }
    return Resolution{desktop->w, desktop->h};
}
} // namespace Client::Platform::Sdl
