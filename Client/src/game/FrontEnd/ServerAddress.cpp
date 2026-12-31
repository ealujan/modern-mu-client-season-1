#include "FrontEnd/ServerAddress.h"

#include "Core/Ascii.h"
#include "Core/Expected.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <system_error>

namespace Client::FrontEnd
{
using Core::Unexpected;

namespace
{
} // namespace

Core::Expected<std::uint16_t, std::string> ParsePort(std::string_view text)
{
    // Digits first, for the message: "12a" (from_chars stops at the "a") and "-1" would say "from 1 to 65535".
    if (text.empty() || !std::ranges::all_of(text, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("the port must be a number"));
    }
    // With only digits, from_chars reads them all, and the only error left is the 16 bits.
    std::uint16_t port = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), port);
    if (result.ec != std::errc{} || port == 0)
    {
        return Unexpected(std::string("the port must be from 1 to 65535"));
    }
    return port;
}

Core::Expected<std::string, std::string> ParseHost(std::string_view text)
{
    if (text.empty() || text.size() > MaxHostBytes)
    {
        return Unexpected(std::format("the host must be 1 to {} bytes", MaxHostBytes));
    }
    if (std::ranges::any_of(text, Core::IsAsciiSpace))
    {
        return Unexpected(std::string("the host cannot have spaces"));
    }
    // A \0 would cut the host in the CL4 c_str().
    if (std::ranges::any_of(text, Core::IsAsciiControl))
    {
        return Unexpected(std::string("the host cannot have control characters"));
    }
    if (std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; }))
    {
        return Unexpected(std::string("the host must be ASCII (a name with accents goes in punycode)"));
    }
    return std::string(text);
}
} // namespace Client::FrontEnd
