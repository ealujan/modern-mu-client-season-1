#pragma once

#include "Data/Models/Model.h"
#include "EngineApi.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <vector>

// A mesh's triangles unrolled to their corners at rest, the form the GPU skinning uploads once per model.
namespace Client::Render
{
// One corner of a triangle: the rest position and normal with the bones that move them (as floats, for a vertex
// attribute), and the texture coordinate.
struct SkinnedCorner
{
    glm::vec3 position{};
    float positionBone = 0.0f;
    glm::vec3 normal{};
    float normalBone = 0.0f;
    glm::vec2 uv{};
};
static_assert(sizeof(SkinnedCorner) == 40);

// Three corners per triangle, in the mesh's order, as the character drawing walks them.
[[nodiscard]] ENGINE_API std::vector<SkinnedCorner> BuildSkinnedCorners(const Data::Models::Mesh& mesh);
} // namespace Client::Render
