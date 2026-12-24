#pragma once

#include "Data/Models/Model.h"
#include "EngineApi.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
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

// How many frames a GPU backend keeps a mesh's corners that no frame draws: a model a map change released stops being
// drawn, and its corners leave the GPU this many frames later. The same for every backend.
inline constexpr std::uint64_t UnusedMeshFrames = 600;

// A mesh's rest position or normal as a vector.
[[nodiscard]] ENGINE_API glm::vec3 ToVec3(const std::array<float, 3>& value);

// True if every vertex and every normal of the mesh names a bone below `boneCount`: the one test of whether a mesh can
// be skinned, for the CPU path and the GPU path alike.
[[nodiscard]] ENGINE_API bool BonesExist(const Data::Models::Mesh& mesh, std::size_t boneCount);

// The fewest bones for which BonesExist holds: one past the highest bone a vertex or a normal names, or std::nullopt
// when one names a negative bone, which no palette has.
[[nodiscard]] ENGINE_API std::optional<std::size_t> BonesNeeded(const Data::Models::Mesh& mesh);

// Three corners per triangle, in the mesh's order, as the character drawing walks them.
[[nodiscard]] ENGINE_API std::vector<SkinnedCorner> BuildSkinnedCorners(const Data::Models::Mesh& mesh);
} // namespace Client::Render
