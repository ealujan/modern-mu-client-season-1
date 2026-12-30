#include "Platform/Sdl/Locales.h"

#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_stdinc.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Client::Platform::Sdl
{
namespace
{
// The array, its locales and their strings are one allocation.
struct SdlLocalesDeleter
{
    void operator()(SDL_Locale** locales) const
    {
        SDL_free(static_cast<void*>(locales));
    }
};
} // namespace

std::vector<std::string> PreferredLanguages()
{
    int count = 0;
    const std::unique_ptr<SDL_Locale*, SdlLocalesDeleter> locales{SDL_GetPreferredLocales(&count)};
    std::vector<std::string> languages;
    if (!locales)
        return languages;
    for (const SDL_Locale* locale : std::span(locales.get(), static_cast<std::size_t>(count)))
        languages.emplace_back(locale->language);
    return languages;
}
} // namespace Client::Platform::Sdl
