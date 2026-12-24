#pragma once

#include <glm/ext/vector_float4.hpp>

#include <cmath>
#include <cstdint>

// A GUI vertex's color as the bytes of RmlUi's colour type, red in the lowest: for the tests that name a color by its
// bytes (a premultiplied tint, a skin's gold).
namespace Client::Tests
{
[[nodiscard]] inline std::uint32_t PackedBytesOf(const glm::vec4& color)
{
    constexpr float MaxByte = 255.0f;
    constexpr std::uint32_t GreenShift = 8;
    constexpr std::uint32_t BlueShift = 16;
    constexpr std::uint32_t AlphaShift = 24;
    const auto byte = [](float channel) { return static_cast<std::uint32_t>(std::lround(channel * MaxByte)); };
    return byte(color.r) | byte(color.g) << GreenShift | byte(color.b) << BlueShift | byte(color.a) << AlphaShift;
}
} // namespace Client::Tests
