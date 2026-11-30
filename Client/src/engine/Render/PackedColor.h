#pragma once

#include <cstdint>

namespace Client::Render
{
// A color as the original packs it in a dword, 0xAABBGGRR: the low byte is red, as 0x465a00 leaves it in 0x554000's
// RGBA buffer (one dword per pixel). 0x80000000 is black with alpha 0x80.
enum class PackedColor : std::uint32_t
{
};

[[nodiscard]] constexpr std::uint32_t BitsOf(PackedColor color) noexcept
{
    return static_cast<std::uint32_t>(color);
}

[[nodiscard]] constexpr std::uint8_t RedOf(PackedColor color) noexcept
{
    return static_cast<std::uint8_t>(BitsOf(color) & 0xffU);
}

[[nodiscard]] constexpr std::uint8_t GreenOf(PackedColor color) noexcept
{
    return static_cast<std::uint8_t>((BitsOf(color) >> 8U) & 0xffU);
}

[[nodiscard]] constexpr std::uint8_t BlueOf(PackedColor color) noexcept
{
    return static_cast<std::uint8_t>((BitsOf(color) >> 16U) & 0xffU);
}

[[nodiscard]] constexpr std::uint8_t AlphaOf(PackedColor color) noexcept
{
    return static_cast<std::uint8_t>(BitsOf(color) >> 24U);
}
} // namespace Client::Render
