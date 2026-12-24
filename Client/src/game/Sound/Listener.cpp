#include "Sound/Listener.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

namespace Client::Sound
{
namespace
{
// Below this length the right has no direction on the ground.
constexpr float LeastRightLength = 1e-4f;
constexpr glm::vec3 FacingWithoutARight{0.0f, 1.0f, 0.0f};
} // namespace

glm::vec3 ListenerForward(const glm::mat4& view)
{
    // The view's first row is the camera's right in world units.
    const glm::vec2 right{view[0][0], view[1][0]};
    const float length = glm::length(right);
    if (length < LeastRightLength)
        return FacingWithoutARight;
    // forward = world up x right, which keeps right = forward x world up.
    return glm::vec3(-right.y, right.x, 0.0f) / length;
}
} // namespace Client::Sound
