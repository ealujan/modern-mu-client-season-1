#pragma once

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

// The float's bits in hex, so a NaN or a -0.0 tells itself apart.
[[nodiscard]] std::string BitsOf(float value);
// "map 25, x 300".
[[nodiscard]] std::string Listed(std::span<const NamedValue> values);
} // namespace Client::Checks
