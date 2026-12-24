#pragma once

#include <glm/ext/vector_float3.hpp>

// How a mesh's rest vertices reach the world, as 0x4ebc80 does it for each caller. The three formulas are the ones of
// Models::SkinMesh, SkinMeshInWorld and SkinMeshAroundBones; the shaders of the GPU backends repeat them.
namespace Client::Render
{
enum class SkinFormula
{
    // Rotated and moved by the bone, times the object's scale plus its position (Models::SkinMesh).
    Object,
    // Only by the world bone, which already carries the object's scale and origin, with the x87 roundings
    // (Models::SkinMeshInWorld).
    World,
    // Rotated by the bone, times `boneScale` plus the bone's translation, then as Object (Models::SkinMeshAroundBones).
    AroundBones
};

struct SkinRecipe
{
    SkinFormula formula = SkinFormula::Object;
    // The object's position and scale: used by Object and AroundBones.
    glm::vec3 position{};
    float scale = 1.0f;
    // Only for AroundBones: exactly 1 takes the Object path, as the original does.
    float boneScale = 1.0f;
};
} // namespace Client::Render
