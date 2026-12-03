#include "Main/FontSearch.h"

#include "App/FontFiles.h"
#include "Platform/Sdl/SystemFonts.h"

namespace Client::Main
{
App::SystemFontSearch PlatformFontSearch()
{
    return Platform::Sdl::HasSystemFontList() ? App::SystemFontSearch(Platform::Sdl::FindSystemFontFile)
                                              : App::SystemFontSearch();
}
} // namespace Client::Main
