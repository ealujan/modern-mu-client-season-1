#pragma once

#include "Core/Ascii.h"

#include <cstddef>
#include <string_view>

// How a line of the .ini reads, the same for who reads the file and who writes it.
namespace Client::App
{
[[nodiscard]] constexpr std::string_view WithoutBlanksAround(std::string_view text)
{
    while (!text.empty() && Core::IsAsciiBlank(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && Core::IsAsciiBlank(text.back()))
        text.remove_suffix(1);
    return text;
}

// Cuts at the first `;` that is at the start or after a space: "a;b" is a value.
[[nodiscard]] constexpr std::string_view WithoutComment(std::string_view line)
{
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == ';' && (i == 0 || Core::IsAsciiBlank(line[i - 1])))
            return line.substr(0, i);
    }
    return line;
}
} // namespace Client::App
