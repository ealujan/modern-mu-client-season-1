#include "Render/Skin/SkinExpansion.h"

#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelVertex.h"
#include "Render/Skin/SkinMath.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/Skin/SkinnedCorners.h"
#include "Render/SpriteVertex.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Client::Render
{
namespace
{
bool IsABone(std::int16_t bone, std::size_t count)
{
    return bone >= 0 && static_cast<std::size_t>(bone) < count;
}

bool BonesExist(const Data::Models::Mesh& mesh, std::size_t count)
{
    for (const Data::Models::Vertex& vertex : mesh.vertices)
    {
        if (!IsABone(vertex.bone, count))
            return false;
    }
    for (const Data::Models::Normal& normal : mesh.normals)
    {
        if (!IsABone(normal.bone, count))
            return false;
    }
    return true;
}

Color Shaded(const Color& color, float light)
{
    return Color{color.red * light, color.green * light, color.blue * light, color.alpha};
}

ModelVertex Expanded(const SkinnedCorner& corner, std::span<const Math::BoneTransform> bones, const SkinRecipe& recipe,
                     const SkinnedLook& look)
{
    const Math::BoneTransform& positionBone = bones[static_cast<std::size_t>(corner.positionBone)];
    const glm::vec3 position = SkinPosition(recipe, positionBone, corner.position);
    Color color = look.color;
    if (look.lit)
    {
        const Math::BoneTransform& normalBone = bones[static_cast<std::size_t>(corner.normalBone)];
        color = Shaded(look.color, NormalLight(SkinNormal(recipe, normalBone, corner.normal)));
    }
    return ModelVertex{position, corner.uv + look.uvShift, color};
}
} // namespace

bool ExpandSkinned(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones, const SkinRecipe& recipe,
                   const SkinnedLook& look, std::span<ModelVertex> out)
{
    if (!BonesExist(mesh, bones.size()))
        return false;
    const std::vector<SkinnedCorner> corners = BuildSkinnedCorners(mesh);
    for (std::size_t index = 0; index < corners.size(); ++index)
        out[index] = Expanded(corners[index], bones, recipe, look);
    return true;
}
} // namespace Client::Render
