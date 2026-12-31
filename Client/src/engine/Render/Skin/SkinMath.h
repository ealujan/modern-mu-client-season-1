#pragma once

#include "EngineApi.h"
#include "Math/HalfLifeMath.h"
#include "Render/Skin/SkinRecipe.h"

#include <glm/ext/vector_float3.hpp>

// The per-vertex math of 0x4ebc80, shared by the CPU skinning (Models::Skinning) and the expansion of the rest corners.
namespace Client::Render
{
// 0x4eff40: with x' and z' relative to the origin, X = (x' + spread) * z' / (z' - 4000) + x' + px and Z = pz + 5.
[[nodiscard]] ENGINE_API glm::vec3 FlattenOnTheGround(const glm::vec3& world, const GroundProjection& ground);

// A rest vertex of `bone` in the world, by the recipe's formula, or on its ground.
[[nodiscard]] ENGINE_API glm::vec3 SkinPosition(const SkinRecipe& recipe, const Math::BoneTransform& bone,
                                                const glm::vec3& rest);

// A rest normal of `bone` rotated, by the recipe's formula (the world one with the x87 roundings).
[[nodiscard]] ENGINE_API glm::vec3 SkinNormal(const SkinRecipe& recipe, const Math::BoneTransform& bone,
                                              const glm::vec3& rest);

// The per-vertex light of 0x4ebc80, with model +0x44 (the copy of object +0xe8): for each normal rotated by its bone,
// unnormalized, max(0.2; 0.8 · L·n + 0.4), with L = (1.3; 0; 2). It is the DAT_006c8818 branch, which is 1 from .data
// and nobody writes.
[[nodiscard]] ENGINE_API float NormalLight(const glm::vec3& worldNormal);
} // namespace Client::Render
