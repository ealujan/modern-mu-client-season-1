#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

// The text of a fixed buffer, which ends at its first '\0' or fills it.
namespace Client::Core
{
[[nodiscard]] constexpr std::string_view UpToNul(std::string_view text)
{
    return text.substr(0, text.find('\0'));
}

template <std::size_t Size> [[nodiscard]] constexpr std::string_view UpToNul(const std::array<char, Size>& text)
{
    return UpToNul(std::string_view(text.data(), text.size()));
}

[[nodiscard]] inline std::string_view UpToNul(std::span<const std::byte> text)
{
    return UpToNul(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()));
}
} // namespace Client::Core
