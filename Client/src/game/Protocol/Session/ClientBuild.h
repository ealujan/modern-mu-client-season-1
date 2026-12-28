#pragma once

#include "Protocol/Session/BuildConstants.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace Client::Protocol::Session
{
// The first `Size` bytes of `text`, padded with \0.
template <std::size_t Size> [[nodiscard]] constexpr std::array<char, Size> PaddedText(std::string_view text)
{
    std::array<char, Size> field{};
    std::ranges::copy(text.substr(0, Size), field.begin());
    return field;
}

// The version and the serial the client gives the GameServer: the original's, or the config's (ADR 0039). The
// GameServer reads the serial up to its first \0, so a shorter one is padded.
struct ClientBuild
{
    std::array<char, VersionSize> version = PaddedText<VersionSize>(ClientVersion);
    std::array<char, SerialSize> serial = PaddedText<SerialSize>(ClientSerial);
};
} // namespace Client::Protocol::Session
