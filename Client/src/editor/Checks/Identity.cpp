#include "Checks/Identity.h"

#include <bit>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Checks
{
std::string BitsOf(float value)
{
    return std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
}

std::string Listed(std::span<const NamedValue> values)
{
    std::string listed;
    for (const NamedValue& value : values)
    {
        if (!listed.empty())
        {
            listed += ", ";
        }
        listed += std::string(value.name) + " " + std::to_string(value.value);
    }
    return listed;
}
} // namespace Client::Checks
