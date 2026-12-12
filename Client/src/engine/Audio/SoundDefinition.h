#pragma once

#include <cstdint>
#include <string_view>

namespace Client::Audio
{
// The volume a sound follows besides the effects level (ADR 0037): the player can turn the ambience and the interface
// down apart from the rest.
enum class SoundGroup : std::uint8_t
{
    Effects,
    Ambience,
    Interface,
};

struct SoundDefinition
{
    std::int32_t id;
    std::string_view path;
    std::uint8_t voices;
    bool positional;
    SoundGroup group = SoundGroup::Effects;
};
} // namespace Client::Audio
