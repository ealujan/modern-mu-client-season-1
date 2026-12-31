#pragma once

#include <glm/ext/vector_float3.hpp>

namespace Client::Render
{
// The colors of a scene, for a target that grades it. The default leaves the air clear.
struct SceneMood
{
    // What the far fades into, and how much of it at most.
    glm::vec3 air{};
    float airMost = 0.0f;
    // What is left of the light in the sun's shadow.
    glm::vec3 shadow{0.40f, 0.43f, 0.52f};
    float exposure = 1.18f;
    glm::vec3 darkTint{0.95f, 0.98f, 1.07f};
    float saturation = 1.10f;
    glm::vec3 brightTint{1.05f, 1.02f, 0.96f};
    float contrast = 0.20f;
};
} // namespace Client::Render
