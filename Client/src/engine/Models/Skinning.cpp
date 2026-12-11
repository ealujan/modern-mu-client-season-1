#include "Models/Skinning.h"

#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Models/Pose.h"
#include "Render/Skin/SkinMath.h"
#include "Render/Skin/SkinRecipe.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Client::Models
{
namespace
{
glm::vec3 ToVec3(const std::array<float, 3>& value)
{
    return {value[0], value[1], value[2]};
}

bool IsABone(std::int16_t bone, std::size_t count)
{
    return bone >= 0 && static_cast<std::size_t>(bone) < count;
}

bool BonesExist(const Data::Models::Mesh& mesh, std::size_t count)
{
    for (const Data::Models::Vertex& vertex : mesh.vertices)
    {
        if (!IsABone(vertex.bone, count))
        {
            return false;
        }
    }
    for (const Data::Models::Normal& normal : mesh.normals)
    {
        if (!IsABone(normal.bone, count))
        {
            return false;
        }
    }
    return true;
}

Render::SkinRecipe RecipeOf(Render::SkinFormula formula, const ObjectTransform& object, float boneScale)
{
    return Render::SkinRecipe{formula, object.position, object.scale, boneScale};
}

// 0x5fcbd0: each normal, rotated by its bone only (or by the world bone with the x87 roundings).
void RotateNormals(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones,
                   const Render::SkinRecipe& recipe, SkinnedMesh& out)
{
    out.normals.clear();
    out.normals.reserve(mesh.normals.size());
    for (const Data::Models::Normal& normal : mesh.normals)
    {
        out.normals.push_back(
            Render::SkinNormal(recipe, bones[static_cast<std::size_t>(normal.bone)], ToVec3(normal.normal)));
    }
}

// Every vertex by its bone with the recipe's formula, then the normals.
void Skin(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones, const Render::SkinRecipe& recipe,
          SkinnedMesh& out)
{
    out.positions.clear();
    out.positions.reserve(mesh.vertices.size());
    for (const Data::Models::Vertex& vertex : mesh.vertices)
    {
        out.positions.push_back(
            Render::SkinPosition(recipe, bones[static_cast<std::size_t>(vertex.bone)], ToVec3(vertex.position)));
    }
    RotateNormals(mesh, bones, recipe, out);
}
} // namespace

bool SkinMesh(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones, const ObjectTransform& object,
              SkinnedMesh& out)
{
    if (!BonesExist(mesh, bones.size()))
    {
        return false;
    }
    Skin(mesh, bones, RecipeOf(Render::SkinFormula::Object, object, 1.0f), out);
    return true;
}

bool SkinMeshInWorld(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> worldBones, SkinnedMesh& out)
{
    if (!BonesExist(mesh, worldBones.size()))
    {
        return false;
    }
    Skin(mesh, worldBones, RecipeOf(Render::SkinFormula::World, ObjectTransform{}, 1.0f), out);
    return true;
}

bool SkinMeshAroundBones(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones,
                         const ObjectTransform& object, float boneScale, SkinnedMesh& out)
{
    if (!BonesExist(mesh, bones.size()))
    {
        return false;
    }
    Skin(mesh, bones, RecipeOf(Render::SkinFormula::AroundBones, object, boneScale), out);
    return true;
}

float NormalLight(const glm::vec3& worldNormal)
{
    return Render::NormalLight(worldNormal);
}

glm::vec3 FlattenOnTheGround(const glm::vec3& world, const glm::vec3& objectPosition, float spread)
{
    constexpr float Horizon = 4000.0f; // 0x6b8c14
    constexpr float Lift = 5.0f;       // 0x6b87f8
    // 0x4f0040..0x4f0074: x' and z' stay unstored on the x87 stack and X comes out in double with a single FSTP; y goes
    // through float (0x4f0052) before py is added.
    const double x = static_cast<double>(world.x) - objectPosition.x;
    const double z = static_cast<double>(world.z) - objectPosition.z;
    const double flatX = (x + spread) * z / (z - Horizon) + x + objectPosition.x;
    return {static_cast<float>(flatX), (world.y - objectPosition.y) + objectPosition.y, objectPosition.z + Lift};
}
} // namespace Client::Models
