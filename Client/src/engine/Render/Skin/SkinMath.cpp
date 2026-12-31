#include "Render/Skin/SkinMath.h"

#include "Math/HalfLifeMath.h"
#include "Math/OriginalRotation.h"
#include "Render/Skin/SkinRecipe.h"

#include <glm/ext/vector_float3.hpp>

namespace Client::Render
{
namespace
{
glm::vec3 InTheWorld(const SkinRecipe& recipe, const Math::BoneTransform& bone, const glm::vec3& rest)
{
    switch (recipe.formula)
    {
    case SkinFormula::World:
        // 0x4ebde2: 0x5fccc0 reads the bone's 3 × 4 by rows.
        return Math::OriginalVectorTransform(rest, Math::OriginalMatrixOf(bone));
    case SkinFormula::AroundBones:
        if (recipe.boneScale != 1.0f)
        {
            const glm::vec3 around = Math::VectorRotate(rest, bone) * recipe.boneScale + glm::vec3(bone[3]);
            return around * recipe.scale + recipe.position;
        }
        break;
    case SkinFormula::Object:
        break;
    }
    return Math::VectorTransform(rest, bone) * recipe.scale + recipe.position;
}
} // namespace

glm::vec3 FlattenOnTheGround(const glm::vec3& world, const GroundProjection& ground)
{
    constexpr float Horizon = 4000.0f; // 0x6b8c14
    constexpr float Lift = 5.0f;       // 0x6b87f8
    // 0x4f0040..0x4f0074: x' and z' stay unstored on the x87 stack and X comes out in double with a single FSTP; y goes
    // through float (0x4f0052) before py is added.
    const glm::vec3& origin = ground.origin;
    const double x = static_cast<double>(world.x) - origin.x;
    const double z = static_cast<double>(world.z) - origin.z;
    const double flatX = (x + ground.spread) * z / (z - Horizon) + x + origin.x;
    return {static_cast<float>(flatX), (world.y - origin.y) + origin.y, origin.z + Lift};
}

glm::vec3 SkinPosition(const SkinRecipe& recipe, const Math::BoneTransform& bone, const glm::vec3& rest)
{
    const glm::vec3 world = InTheWorld(recipe, bone, rest);
    return recipe.ground.has_value() ? FlattenOnTheGround(world, *recipe.ground) : world;
}

glm::vec3 SkinNormal(const SkinRecipe& recipe, const Math::BoneTransform& bone, const glm::vec3& rest)
{
    if (recipe.formula == SkinFormula::World)
    {
        // 0x4ebf70: 0x5fcbd0 reads the bone's 3 × 4 by rows.
        return Math::OriginalVectorRotate(rest, Math::OriginalMatrixOf(bone));
    }
    return Math::VectorRotate(rest, bone);
}

float NormalLight(const glm::vec3& worldNormal)
{
    // The one with DAT_006c8818 at 1 (0x4ebca1..0x4ebcaf): nobody writes that flag.
    constexpr glm::vec3 Light{1.3f, 0.0f, 2.0f};
    constexpr float Gain = 0.8f;    // 0x6b8a38
    constexpr float Ambient = 0.4f; // 0x6b87b4
    constexpr float Darkest = 0.2f; // 0x6b8854
    // In the order of 0x4ebc80: y, x and z.
    const float lit = (Light.y * worldNormal.y + Light.x * worldNormal.x + Light.z * worldNormal.z) * Gain + Ambient;
    return lit < Darkest ? Darkest : lit;
}
} // namespace Client::Render
