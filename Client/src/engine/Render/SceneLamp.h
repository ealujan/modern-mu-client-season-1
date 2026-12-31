#pragma once

#include <glm/ext/vector_float3.hpp>

namespace Client::Render
{
// A light of the scene: a lamp, a fire or a spell. Its place is in the world.
struct SceneLamp
{
    glm::vec3 position{};
    glm::vec3 color{};
    // How far it reaches.
    float reach = 0.0f;
};
} // namespace Client::Render
