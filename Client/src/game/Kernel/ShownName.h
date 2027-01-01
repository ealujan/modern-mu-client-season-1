#pragma once

#include "Core/CStrings.h"
#include "Core/TextCodec.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

// A player's or a guild's name stays in the bytes it arrived in: it is compared and sent like that. What the player
// reads is this copy of it, decoded with the server's code page.
namespace Client::Kernel
{
[[nodiscard]] inline std::string ShownName(std::string_view name, Core::TextEncoding server)
{
    const std::string_view shown = Core::UpToNul(name);
    return Core::Decode(server, std::as_bytes(std::span(shown)));
}

template <typename Byte, std::size_t Size>
[[nodiscard]] std::string ShownName(const std::array<Byte, Size>& name, Core::TextEncoding server)
{
    return ShownName(std::string_view(reinterpret_cast<const char*>(name.data()), name.size()), server);
}
} // namespace Client::Kernel
