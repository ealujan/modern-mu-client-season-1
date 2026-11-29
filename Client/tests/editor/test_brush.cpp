#include "Tools/Brush.h"

#include "Document/CellCommands.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <vector>

namespace
{
using Client::Document::CellRect;
using Client::Tools::BrushWeight;
using Client::Tools::DabBounds;

TEST(BrushTest, WeighsOneAtTheCenterAndZeroAtTheRadius)
{
    EXPECT_EQ(BrushWeight(0.0f, 100.0f), 1.0f);
    EXPECT_EQ(BrushWeight(10000.0f, 100.0f), 0.0f);
    EXPECT_EQ(BrushWeight(20000.0f, 100.0f), 0.0f);
}

TEST(BrushTest, WeighsAQuarterAtHalfTheSquaredRadius)
{
    EXPECT_EQ(BrushWeight(5000.0f, 100.0f), 0.25f);
}

TEST(BrushTest, BoundsHoldTheVerticesInsideTheRadius)
{
    const std::vector<glm::vec2> path{{1000.0f, 1000.0f}};

    EXPECT_EQ(DabBounds(path, 200.0f, true), (CellRect{8, 8, 13, 13}));
    EXPECT_EQ(DabBounds(path, 50.0f, false), (CellRect{9, 9, 11, 11}));
}

TEST(BrushTest, BoundsAreClippedToTheGrid)
{
    const std::vector<glm::vec2> path{{0.0f, 0.0f}, {25600.0f, 25600.0f}};

    EXPECT_EQ(DabBounds(path, 300.0f, true), (CellRect{0, 0, 256, 256}));
    EXPECT_EQ(DabBounds(std::vector<glm::vec2>{{-1000.0f, -1000.0f}}, 300.0f, true), (CellRect{0, 0, 0, 0}));
}
} // namespace
