#pragma once

#include "EngineApi.h"

#include <cstddef>
#include <optional>
#include <span>

#include <glm/ext/vector_float3.hpp>

namespace Client::Audio
{
// One copy of a sound, as the backend sees it when the game asks for the sound again.
struct VoiceState
{
    bool playing = false;
    std::optional<glm::vec3> origin;
};

// Two requests closer than this (one tile, in world units) come from the same source.
inline constexpr float SameSourceDistance = 100.0f;

// The copy a request starts, or none when no copy should start. Without an origin, for a loop or with one copy it is
// always the first, which then follows the rules of a single sound (resume, change the loop, or restart). With an
// origin, a playing copy within SameSourceDistance means the same source is asking again: none. Otherwise the first
// copy that is not playing, searching from next and wrapping around, or none when every copy plays.
[[nodiscard]] ENGINE_API std::optional<std::size_t>
PickVoice(std::span<const VoiceState> voices, std::optional<glm::vec3> origin, bool loop, std::size_t next);
} // namespace Client::Audio
