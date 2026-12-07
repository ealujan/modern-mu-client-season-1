#include "Platform/DisplayMode.h"

#include "Core/Ascii.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace Client::Platform
{
namespace
{
constexpr std::array<std::string_view, 3> Names{"windowed", "borderless", "fullscreen"};
constexpr std::array<DisplayMode, 3> Modes{DisplayMode::Windowed, DisplayMode::Borderless, DisplayMode::Fullscreen};
} // namespace

std::optional<DisplayMode> ParseDisplayMode(std::string_view text)
{
    for (std::size_t i = 0; i < Names.size(); ++i)
    {
        if (Core::EqualsIgnoringAsciiCase(text, Names[i]))
            return Modes[i];
    }
    return std::nullopt;
}

std::string_view DisplayModeName(DisplayMode mode)
{
    return Names[static_cast<std::size_t>(mode)];
}
} // namespace Client::Platform
