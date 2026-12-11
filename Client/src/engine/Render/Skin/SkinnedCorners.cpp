#include "Render/Skin/SkinnedCorners.h"

#include "Data/Models/Model.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Client::Render
{
namespace
{
constexpr std::size_t CornersPerTriangle = 3;

SkinnedCorner CornerOf(const Data::Models::Mesh& mesh, const Data::Models::Triangle& triangle, std::size_t corner)
{
    const Data::Models::Vertex& vertex = mesh.vertices[static_cast<std::size_t>(triangle.vertices[corner])];
    const Data::Models::Normal& normal = mesh.normals[static_cast<std::size_t>(triangle.normals[corner])];
    const Data::Models::TexCoord& texCoord = mesh.texCoords[static_cast<std::size_t>(triangle.texCoords[corner])];
    return SkinnedCorner{ToVec3(vertex.position), static_cast<float>(vertex.bone), ToVec3(normal.normal),
                         static_cast<float>(normal.bone), glm::vec2{texCoord.u, texCoord.v}};
}
} // namespace

glm::vec3 ToVec3(const std::array<float, 3>& value)
{
    return {value[0], value[1], value[2]};
}

bool BonesExist(const Data::Models::Mesh& mesh, std::size_t boneCount)
{
    const std::optional<std::size_t> needed = BonesNeeded(mesh);
    return needed.has_value() && *needed <= boneCount;
}

std::optional<std::size_t> BonesNeeded(const Data::Models::Mesh& mesh)
{
    std::int16_t highest = -1;
    for (const Data::Models::Vertex& vertex : mesh.vertices)
    {
        if (vertex.bone < 0)
            return std::nullopt;
        highest = std::max(highest, vertex.bone);
    }
    for (const Data::Models::Normal& normal : mesh.normals)
    {
        if (normal.bone < 0)
            return std::nullopt;
        highest = std::max(highest, normal.bone);
    }
    return static_cast<std::size_t>(highest + 1);
}

std::vector<SkinnedCorner> BuildSkinnedCorners(const Data::Models::Mesh& mesh)
{
    std::vector<SkinnedCorner> corners;
    corners.reserve(mesh.triangles.size() * CornersPerTriangle);
    for (const Data::Models::Triangle& triangle : mesh.triangles)
    {
        for (std::size_t corner = 0; corner < CornersPerTriangle; ++corner)
            corners.push_back(CornerOf(mesh, triangle, corner));
    }
    return corners;
}
} // namespace Client::Render
