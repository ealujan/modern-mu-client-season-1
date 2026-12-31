#pragma once

#include <bit>
#include <cstdint>

// The original's 32-bit ADD, SUB and IMUL, which wrap where C++'s signed arithmetic overflows.
namespace Client::Math
{
[[nodiscard]] constexpr std::uint32_t Unsigned(std::int32_t value)
{
    return std::bit_cast<std::uint32_t>(value);
}

[[nodiscard]] constexpr std::int32_t Wrapped(std::uint32_t value)
{
    return std::bit_cast<std::int32_t>(value);
}

[[nodiscard]] constexpr std::int32_t WrappedAdd(std::int32_t a, std::int32_t b)
{
    return Wrapped(Unsigned(a) + Unsigned(b));
}

[[nodiscard]] constexpr std::int32_t WrappedSubtract(std::int32_t a, std::int32_t b)
{
    return Wrapped(Unsigned(a) - Unsigned(b));
}
} // namespace Client::Math
