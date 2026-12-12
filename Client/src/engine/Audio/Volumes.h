#pragma once

#include <cstdint>

namespace Client::Audio
{
inline constexpr std::uint8_t MaxVolumePercent = 100;

// The player's volumes in percent (ADR 0037), on top of the game's 0 to 9 effects level: the whole mix, the music
// and the effects' ambience and interface groups.
struct Volumes
{
    std::uint8_t master = MaxVolumePercent;
    std::uint8_t music = MaxVolumePercent;
    std::uint8_t ambience = MaxVolumePercent;
    // Not `interface`: Windows' headers define it as a macro.
    std::uint8_t interfaceSounds = MaxVolumePercent;
};
} // namespace Client::Audio
