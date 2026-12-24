#include "Sound/Listener.h"

#include <gtest/gtest.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

namespace Client::Sound
{
namespace
{
constexpr glm::vec3 WorldUp{0.0f, 0.0f, 1.0f};
constexpr float Tolerance = 1e-5f;

void ExpectNear(const glm::vec3& actual, const glm::vec3& expected)
{
    EXPECT_NEAR(actual.x, expected.x, Tolerance);
    EXPECT_NEAR(actual.y, expected.y, Tolerance);
    EXPECT_NEAR(actual.z, expected.z, Tolerance);
}

TEST(ListenerTest, TheIdentityViewFacesY)
{
    ExpectNear(ListenerForward(glm::mat4{1.0f}), glm::vec3(0.0f, 1.0f, 0.0f));
}

TEST(ListenerTest, ACameraLookingDownFacesItsWayOnTheGround)
{
    const glm::mat4 view = glm::lookAt(glm::vec3(1000.0f, 400.0f, 800.0f), glm::vec3(1000.0f, 1000.0f, 0.0f), WorldUp);

    ExpectNear(ListenerForward(view), glm::vec3(0.0f, 1.0f, 0.0f));
}

TEST(ListenerTest, ATurnedCameraKeepsItsRightOnTheRight)
{
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f, 0.0f, 500.0f), glm::vec3(300.0f, -300.0f, 0.0f), WorldUp);
    const glm::vec3 cameraRight{view[0][0], view[1][0], view[2][0]};

    const glm::vec3 forward = ListenerForward(view);

    ExpectNear(forward, glm::vec3(0.70710678f, -0.70710678f, 0.0f));
    ExpectNear(glm::cross(forward, WorldUp), cameraRight);
}

TEST(ListenerTest, AViewWithoutARightOnTheGroundFacesY)
{
    // Rolled on its side: the camera's right is world up.
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

    ExpectNear(ListenerForward(view), glm::vec3(0.0f, 1.0f, 0.0f));
}
} // namespace
} // namespace Client::Sound
