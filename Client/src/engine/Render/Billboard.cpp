#include "Render/Billboard.h"

#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Math/OriginalRotation.h"
#include "Render/ModelVertex.h"
#include "Render/SpriteVertex.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Client::Render
{
namespace
{
using Math::F32;

constexpr int ThreeComponents = 3;
constexpr double Half = Math::HalfAsDouble;
} // namespace

Math::OriginalMatrix ViewRows(const glm::mat4& view)
{
    Math::OriginalMatrix rows{};
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            rows[static_cast<std::size_t>((i * 4) + j)] = view[j][i];
        }
    }
    return rows;
}

std::array<BillboardCorner, 4> MakeBillboardGeometry(const Math::OriginalMatrix& view, const glm::vec3& position,
                                                     float width, float height, float rotation, glm::vec2 uv,
                                                     glm::vec2 uvSize)
{
    const glm::vec3 eye = Math::OriginalVectorTransform(position, view);
    // The half width stays on the x87 stack (exact) and is also stored as float; the half height, as float.
    const double halfWidth = static_cast<double>(width) * Half;
    const float halfWidthFloat = F32(halfWidth);
    const float halfHeight = F32(static_cast<double>(height) * Half);
    std::array<BillboardCorner, 4> corners{};
    // 621451–62145c: TEST AH,40 also takes the no-rotation path for unordered.
    if (rotation == 0.0f || std::isnan(rotation))
    {
        const float left = F32(static_cast<double>(eye.x) - halfWidth);
        const float right = F32(static_cast<double>(eye.x) + static_cast<double>(halfWidthFloat));
        const float bottom = F32(static_cast<double>(eye.y) - static_cast<double>(halfHeight));
        const float top = F32(static_cast<double>(eye.y) + static_cast<double>(halfHeight));
        corners[0].position = {left, bottom, eye.z};
        corners[1].position = {right, bottom, eye.z};
        corners[2].position = {right, top, eye.z};
        corners[3].position = {left, top, eye.z};
    }
    else
    {
        const std::array<glm::vec3, 4> local{
            glm::vec3(-halfWidthFloat, -halfHeight, eye.z), glm::vec3(halfWidthFloat, -halfHeight, eye.z),
            glm::vec3(halfWidthFloat, halfHeight, eye.z), glm::vec3(-halfWidthFloat, halfHeight, eye.z)};
        const Math::OriginalMatrix spin = Math::OriginalAngleMatrix({0.0f, 0.0f, rotation});
        for (std::size_t k = 0; k < local.size(); ++k)
        {
            const glm::vec3 rotated = Math::OriginalVectorRotate(local[k], spin);
            corners[k].position = {F32(static_cast<double>(eye.x) + static_cast<double>(rotated.x)),
                                   F32(static_cast<double>(eye.y) + static_cast<double>(rotated.y)), rotated.z};
        }
    }
    const float uRight = F32(static_cast<double>(uv.x) + static_cast<double>(uvSize.x));
    const float vBottom = F32(static_cast<double>(uv.y) + static_cast<double>(uvSize.y));
    corners[0].uv = {uv.x, vBottom};
    corners[1].uv = {uRight, vBottom};
    corners[2].uv = {uRight, uv.y};
    corners[3].uv = {uv.x, uv.y};
    return corners;
}
Color MakeBillboardColor(const glm::vec3& light, std::int32_t selector, int components)
{
    if (components == ThreeComponents)
    {
        return Color{light.x, light.y, light.z, 1.0f};
    }
    else
    {
        return Color{light.x, light.y, light.z, selector == OpaqueAlphaBillboardSlot ? 1.0f : light.x};
    }
}
Billboard MakeBillboard(const Math::OriginalMatrix& view, const glm::vec3& position, float width, float height,
                        const glm::vec3& light, float rotation, glm::vec2 uv, glm::vec2 uvSize, std::uint16_t slot,
                        int components)
{
    const auto corners = MakeBillboardGeometry(view, position, width, height, rotation, uv, uvSize);
    const Color color = MakeBillboardColor(light, slot, components);
    return Billboard{corners, color};
}

std::array<ModelVertex, 4> VerticesOf(const Billboard& billboard)
{
    std::array<ModelVertex, 4> vertices{};
    for (std::size_t corner = 0; corner < vertices.size(); ++corner)
        vertices[corner] = {billboard.corners[corner].position, billboard.corners[corner].uv, billboard.color};
    return vertices;
}
} // namespace Client::Render
