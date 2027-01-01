#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// The pieces of a finding's identity and message.
namespace Client::Checks
{
struct NamedValue
{
    std::string_view name;
    int value = 0;
};

// What the server's tables keep of a value: its low byte.
[[nodiscard]] constexpr int StoredByte(int value)
{
    return static_cast<std::uint8_t>(value);
}

// The float's bits in hex, so a NaN or a -0.0 tells itself apart.
[[nodiscard]] std::string BitsOf(float value);
// "map 25, x 300".
[[nodiscard]] std::string Listed(std::span<const NamedValue> values);
} // namespace Client::Checks
