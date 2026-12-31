#pragma once

#include "Math/Ftol.h"

#include <bit>
#include <cstdint>

// What the original's x87 code does with a value: store it as a float, load a float as a double, truncate it with
// 0x69fd3c, or go between a float and its bits.
namespace Client::Math
{
[[nodiscard]] constexpr float F32(double value)
{
    return static_cast<float>(value);
}

[[nodiscard]] constexpr double D(float value)
{
    return static_cast<double>(value);
}

[[nodiscard]] inline std::int32_t Truncate(double value)
{
    return FtolLow(value);
}

[[nodiscard]] constexpr std::uint32_t Bits(float value)
{
    return std::bit_cast<std::uint32_t>(value);
}

[[nodiscard]] constexpr float FloatOf(std::uint32_t bits)
{
    return std::bit_cast<float>(bits);
}

// An integer added to a float, stored back as a float.
[[nodiscard]] constexpr float Shifted(int by, float value)
{
    return F32(static_cast<double>(by) + static_cast<double>(value));
}
} // namespace Client::Math
