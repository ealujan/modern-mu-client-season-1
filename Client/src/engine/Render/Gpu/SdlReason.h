#pragma once

#include <SDL3/SDL_error.h>

#include <string>

namespace Client::Render::Gpu
{
// `what`, and what SDL says about it.
[[nodiscard]] inline std::string SdlReason(const std::string& what)
{
    return what + ": " + SDL_GetError();
}
} // namespace Client::Render::Gpu
