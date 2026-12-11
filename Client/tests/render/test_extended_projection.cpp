#include "Render/Pass3D.h"

#include "Core/PixelSize.h"
#include "Math/RoundedTransforms.h"
#include "Render/ScreenLayout.h"

#include <gtest/gtest.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int4.hpp>
#include <glm/trigonometric.hpp>

#include <bit>
#include <cstdint>
#include <optional>

// ADR 0031: the world pass reaches the screen's bottom on an anchored screen, and its top rows keep the picture
// 0x620db0's gluPerspective would give them.
namespace
{
using Client::Core::PixelSize;
using Client::Render::Camera3D;
using Client::Render::Pass3D;
using Client::Render::ViewportRect;

constexpr ViewportRect GameWorld{0, 0, 640, 432};
constexpr PixelSize Wide1920{1920, 1080};

Camera3D LorenciaCamera()
{
    return Camera3D{.position = {13800.0f, 11500.0f, 1100.0f},
                    .angles = {-48.5f, 0.0f, -45.0f},
                    .fieldOfView = 35.0f,
                    .nearPlane = 20.0f,
                    .farPlane = 2000.0f};
}

TEST(ExtendedProjection, WithoutExtensionIsGluPerspective)
{
    const glm::mat4 extended = Client::Render::ExtendedPerspective(glm::radians(35.0f), 1.6f, 20.0f, 2800.0f, 972, 0);
    const glm::mat4 perspective = Client::Math::RoundedPerspective(glm::radians(35.0f), 1.6f, 20.0f, 2800.0f);
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
            EXPECT_EQ(std::bit_cast<std::uint32_t>(extended[column][row]),
                      std::bit_cast<std::uint32_t>(perspective[column][row]));
    }
}

TEST(ExtendedProjection, TheRectangleOverloadIsTheOriginalPass)
{
    const Pass3D rectangle = Client::Render::MakePass3D(Wide1920, GameWorld, LorenciaCamera());
    const Pass3D scaled =
        Client::Render::MakePass3D(Wide1920, Client::Render::ScaledViewport(Wide1920, GameWorld), 0, LorenciaCamera());
    EXPECT_EQ(rectangle.viewport, scaled.viewport);
    EXPECT_EQ(rectangle.projection, scaled.projection);
    EXPECT_EQ(scaled.extendedBelow, 0);
}

// A point on row 500 of the 984 the pass on the 1080p Hud draws (2x, from the screen's top: decision 10) lands on row
// 500 of the 1080 the extended one draws, and on the same column.
TEST(ExtendedProjection, TheTopRowsKeepTheirPicture)
{
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide1920);
    const Pass3D original = Client::Render::MakePass3D(Wide1920, glm::ivec4(0, 96, 1920, 984), 0, LorenciaCamera());
    const Pass3D extended = Client::Render::MakePass3D(Wide1920, layout.WorldViewport(GameWorld),
                                                       layout.WorldExtensionBelow(GameWorld), LorenciaCamera());
    ASSERT_EQ(extended.viewport, glm::ivec4(0, 0, 1920, 1080));
    ASSERT_EQ(extended.extendedBelow, 96);
    const auto [origin, end] = original.RayThrough(700.0f, 540.0f);
    const glm::vec3 point = origin + ((end - origin) * 0.3f);
    const std::optional<glm::vec2> before = original.Project(point);
    const std::optional<glm::vec2> after = extended.Project(point);
    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(after.has_value());
    EXPECT_NEAR(after->x, before->x, 0.01f);
    EXPECT_NEAR(after->y, before->y, 0.01f);
}

// The picture's center row is the center row of 0x620db0's pass: the ray through it is the same.
TEST(ExtendedProjection, TheRayThroughThePictureCenterIsTheOriginals)
{
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide1920);
    const Pass3D original = Client::Render::MakePass3D(Wide1920, glm::ivec4(0, 96, 1920, 984), 0, LorenciaCamera());
    const Pass3D extended = Client::Render::MakePass3D(Wide1920, layout.WorldViewport(GameWorld),
                                                       layout.WorldExtensionBelow(GameWorld), LorenciaCamera());
    const auto [originBefore, endBefore] = original.RayThrough(960.0f, 492.0f);
    const auto [originAfter, endAfter] = extended.RayThrough(960.0f, 492.0f);
    EXPECT_NEAR(endAfter.x, endBefore.x, 0.05f);
    EXPECT_NEAR(endAfter.y, endBefore.y, 0.05f);
    EXPECT_NEAR(endAfter.z, endBefore.z, 0.05f);
}
} // namespace
