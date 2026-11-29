#include "TopView/BrushCells.h"

#include <gtest/gtest.h>

#include <vector>

namespace
{
using Client::TopView::BrushCells;
using Client::TopView::CellWeight;

TEST(BrushCellsTest, CoversTheDab)
{
    const std::vector<CellWeight> cells = BrushCells({150.0f, 150.0f}, 101.0f, false);

    ASSERT_EQ(cells.size(), 5U);
    EXPECT_EQ(cells[0].x, 1);
    EXPECT_EQ(cells[0].y, 0);
    EXPECT_GT(cells[0].weight, 0.0f);
    EXPECT_EQ(cells[2].x, 1);
    EXPECT_EQ(cells[2].y, 1);
    EXPECT_FLOAT_EQ(cells[2].weight, 1.0f);
    EXPECT_EQ(cells[4].x, 1);
    EXPECT_EQ(cells[4].y, 2);
}

TEST(BrushCellsTest, StaysInTheGrid)
{
    const std::vector<CellWeight> cells = BrushCells({0.0f, 0.0f}, 100.0f, true);

    ASSERT_EQ(cells.size(), 1U);
    EXPECT_EQ(cells.front().x, 0);
    EXPECT_EQ(cells.front().y, 0);
    EXPECT_FLOAT_EQ(cells.front().weight, 1.0f);
}
} // namespace
