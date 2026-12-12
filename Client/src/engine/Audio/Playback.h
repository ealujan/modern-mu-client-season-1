#pragma once

#include "Audio/Environment.h"
#include "Audio/Volumes.h"

#include <cstdint>
#include <optional>
#include <string_view>

#include <glm/ext/vector_float3.hpp>

namespace Client::Audio
{
class IPlayback
{
public:
    virtual ~IPlayback() = default;
    virtual void PlaySound(std::int32_t id, std::optional<glm::vec3> origin, bool loop) = 0;
    virtual void StopSound(std::int32_t id, bool rewind) = 0;
    virtual void SetEffectsVolume(std::uint8_t level) = 0;
    // Where the player hears from: the position in world units and the facing on the ground. A positional sound to the
    // right of the facing (forward x world up, MU's z) sounds on the right.
    virtual void SetListener(glm::vec3 position, glm::vec3 forward) = 0;
    // The player's volumes, which the music and every sound follow from then on.
    virtual void SetVolumes(const Volumes&) {}
    // The map's echo or muffle on the effects and the ambience; the music and the interface stay as they are.
    virtual void SetEnvironment(Environment) {}
    virtual void RegisterSound(std::int32_t, std::string_view) {}
    virtual void ReleaseWorldSounds() {}
};
} // namespace Client::Audio
