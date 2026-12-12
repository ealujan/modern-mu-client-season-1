#include "Models/Skinning.h"

#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Models/Pose.h"
#include "Render/Skin/SkinMath.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/Skin/SkinnedCorners.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Models
{
namespace
{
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
            Render::SkinNormal(recipe, bones[static_cast<std::size_t>(normal.bone)], Render::ToVec3(normal.normal)));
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
        out.positions.push_back(Render::SkinPosition(recipe, bones[static_cast<std::size_t>(vertex.bone)],
                                                     Render::ToVec3(vertex.position)));
    }
    RotateNormals(mesh, bones, recipe, out);
}
} // namespace

bool SkinMeshWith(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones,
                  const Render::SkinRecipe& recipe, SkinnedMesh& out)
{
    if (!Render::BonesExist(mesh, bones.size()))
    {
        return false;
    }
    Skin(mesh, bones, recipe, out);
    return true;
}

bool SkinMesh(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones, const ObjectTransform& object,
              SkinnedMesh& out)
{
    return SkinMeshWith(mesh, bones, RecipeOf(Render::SkinFormula::Object, object, 1.0f), out);
}

bool SkinMeshInWorld(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> worldBones, SkinnedMesh& out)
{
    return SkinMeshWith(mesh, worldBones, RecipeOf(Render::SkinFormula::World, ObjectTransform{}, 1.0f), out);
}

bool SkinMeshAroundBones(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones,
                         const ObjectTransform& object, float boneScale, SkinnedMesh& out)
{
    return SkinMeshWith(mesh, bones, RecipeOf(Render::SkinFormula::AroundBones, object, boneScale), out);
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
