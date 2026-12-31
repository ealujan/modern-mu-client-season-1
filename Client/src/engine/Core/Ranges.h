#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <type_traits>

namespace Client::Core
{
// first ≤ value ≤ last.
template <typename Value>
[[nodiscard]] constexpr bool IsWithin(Value value, std::type_identity_t<Value> first, std::type_identity_t<Value> last)
{
    return value >= first && value <= last;
}

template <typename Value, std::size_t Size>
[[nodiscard]] constexpr bool IsOneOf(std::type_identity_t<Value> value, const std::array<Value, Size>& values)
{
    return std::ranges::find(values, value) != values.end();
}
} // namespace Client::Core
