#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// The values of a byte span that the caller already knows to hold them. ByteReader is for what may end early.
namespace Client::Core
{
[[nodiscard]] constexpr std::uint8_t U8At(std::span<const std::byte> bytes, std::size_t at)
{
    return std::to_integer<std::uint8_t>(bytes[at]);
}

[[nodiscard]] constexpr std::uint16_t U16LeAt(std::span<const std::byte> bytes, std::size_t at)
{
    return static_cast<std::uint16_t>(U8At(bytes, at) | (U8At(bytes, at + 1) << 8));
}

[[nodiscard]] constexpr std::uint16_t U16BeAt(std::span<const std::byte> bytes, std::size_t at)
{
    return static_cast<std::uint16_t>((U8At(bytes, at) << 8) | U8At(bytes, at + 1));
}

[[nodiscard]] constexpr std::array<std::byte, 2> LeBytesOf(std::uint16_t value)
{
    return {static_cast<std::byte>(value & 0xffu), static_cast<std::byte>(value >> 8)};
}

[[nodiscard]] inline std::string_view TextOf(std::span<const std::byte> bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}
} // namespace Client::Core
