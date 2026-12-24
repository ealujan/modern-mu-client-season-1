#include "Audio/VoicePicker.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

namespace Client::Audio
{
namespace
{
bool SameSource(const VoiceState& voice, glm::vec3 origin)
{
    if (!voice.playing || !voice.origin)
    {
        return false;
    }
    const glm::vec3 apart = *voice.origin - origin;
    return glm::dot(apart, apart) < SameSourceDistance * SameSourceDistance;
}
} // namespace

std::optional<std::size_t> PickVoice(std::span<const VoiceState> voices, std::optional<glm::vec3> origin, bool loop,
                                     std::size_t next)
{
    if (voices.empty())
    {
        return std::nullopt;
    }
    if (!origin || loop || voices.size() == 1)
    {
        return 0;
    }
    if (std::ranges::any_of(voices, [&](const VoiceState& voice) { return SameSource(voice, *origin); }))
    {
        return std::nullopt;
    }
    for (std::size_t step = 0; step < voices.size(); ++step)
    {
        const std::size_t index = (next + step) % voices.size();
        if (!voices[index].playing)
        {
            return index;
        }
    }
    return std::nullopt;
}
} // namespace Client::Audio
