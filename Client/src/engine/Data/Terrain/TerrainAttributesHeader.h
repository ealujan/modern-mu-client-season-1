#pragma once

#include <cstddef>
#include <span>

namespace Client::Data::Terrain
{
// The plain header is 00 N FF FF (005f8390-encterrain-att.md, "Formato"): the first byte and the last two are fixed,
// and the middle one is the world, checked separately.
inline constexpr std::byte HeaderStart{0x00};
inline constexpr std::byte HeaderEnd{0xFF};

[[nodiscard]] inline bool IsTheHeader(std::span<const std::byte> plain)
{
    return plain[0] == HeaderStart && plain[2] == HeaderEnd && plain[3] == HeaderEnd;
}
} // namespace Client::Data::Terrain
