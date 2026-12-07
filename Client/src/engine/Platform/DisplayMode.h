#pragma once

#include "EngineApi.h"

#include <cstdint>
#include <optional>
#include <string_view>

// How the window covers the screen: framed, as the original's, or over the whole display like MuMain's options
// (Windowed, Borderless fullscreen and Fullscreen).
namespace Client::Platform
{
enum class DisplayMode : std::uint8_t
{
    // A framed window that does not resize.
    Windowed,
    // Over the desktop, at its size.
    Borderless,
    // The display switches to the closest mode it has to the size asked.
    Fullscreen,
};

// windowed, borderless or fullscreen, in any case.
[[nodiscard]] ENGINE_API std::optional<DisplayMode> ParseDisplayMode(std::string_view text);
[[nodiscard]] ENGINE_API std::string_view DisplayModeName(DisplayMode mode);
} // namespace Client::Platform
