#include "Terrain/TerrainCulling.h"

#include "Render/ScreenLayout.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_int4.hpp>

#include <cstdint>

// The width the game's trapezoid and planes are sized by (ADR 0031): the world width at the original's sizes, the
// world pass's real aspect on an anchored screen.
namespace
{
using Client::Render::LayoutKind;
using Client::Terrain::CullingWidthOf;

// GameWorldViewport's 432 rows.
constexpr std::int32_t GameRows = 432;

TEST(CullingWidth, OriginalKeepsTheWorldWidth)
{
    EXPECT_EQ(CullingWidthOf(LayoutKind::Original, 450, glm::ivec4(0, 108, 1350, 972), GameRows), 450);
    EXPECT_EQ(CullingWidthOf(LayoutKind::Original, 640, glm::ivec4(0, 0, 2560, 972), GameRows), 640);
}

TEST(CullingWidth, FourThreeAnchoredRoundsBack)
{
    EXPECT_EQ(CullingWidthOf(LayoutKind::Anchored, 640, glm::ivec4(0, 87, 1152, 777), GameRows), 640);
}

TEST(CullingWidth, SixteenNine)
{
    EXPECT_EQ(CullingWidthOf(LayoutKind::Anchored, 640, glm::ivec4(0, 108, 1920, 972), GameRows), 853);
}

TEST(CullingWidth, TwentyOneNine)
{
    EXPECT_EQ(CullingWidthOf(LayoutKind::Anchored, 640, glm::ivec4(0, 0, 2560, 972), GameRows), 1138);
}

TEST(CullingWidth, TwoWindowsAt21x9)
{
    EXPECT_EQ(CullingWidthOf(LayoutKind::Anchored, 260, glm::ivec4(0, 0, 1705, 972), GameRows), 758);
    EXPECT_EQ(CullingWidthOf(LayoutKind::Anchored, 260, glm::ivec4(0, 0, 200, 972), GameRows), 260);
}

TEST(CullingWidth, AnEmptyViewportKeepsTheWorldWidth)
{
    EXPECT_EQ(CullingWidthOf(LayoutKind::Anchored, 640, glm::ivec4(0, 0, 1920, 0), GameRows), 640);
}
} // namespace
