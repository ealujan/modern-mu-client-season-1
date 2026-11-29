#include "TopView/Viewport.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

namespace
{
using Client::TopView::Viewport;

TEST(ViewportTest, ToWorldAndBackIsTheSamePoint)
{
    Viewport viewport({640.0f, 512.0f});
    viewport.Pan({17.0f, -9.0f});
    const glm::vec2 pixel{123.0f, 234.0f};

    EXPECT_EQ(viewport.ToPixel(viewport.ToWorld(pixel)), pixel);
}

TEST(ViewportTest, ZoomKeepsThePointUnderTheCursor)
{
    Viewport viewport({640.0f, 512.0f});
    const glm::vec2 cursor{103.0f, 117.0f};
    const glm::vec2 before = viewport.ToWorld(cursor);

    viewport.ZoomAt(cursor, 2.0f);

    EXPECT_EQ(viewport.ToPixel(before), cursor);
    EXPECT_FLOAT_EQ(viewport.PixelsPerCell(), 4.0f);
}

TEST(ViewportTest, ZoomStopsAtItsLimits)
{
    Viewport viewport({640.0f, 512.0f});

    viewport.ZoomAt({100.0f, 100.0f}, 0.001f);
    EXPECT_FLOAT_EQ(viewport.PixelsPerCell(), 0.5f);
    viewport.ZoomAt({100.0f, 100.0f}, 1000.0f);
    EXPECT_FLOAT_EQ(viewport.PixelsPerCell(), 64.0f);
}

TEST(ViewportTest, FitShowsTheWholeGrid)
{
    Viewport viewport({640.0f, 512.0f});
    EXPECT_EQ(viewport.ToPixel({0.0f, 0.0f}), (glm::vec2{64.0f, 0.0f}));
    EXPECT_EQ(viewport.ToPixel({25600.0f, 25600.0f}), (glm::vec2{576.0f, 512.0f}));

    viewport.Resize({512.0f, 768.0f});
    viewport.ZoomAt({200.0f, 150.0f}, 4.0f);
    viewport.Pan({-30.0f, 90.0f});
    viewport.Fit();

    EXPECT_EQ(viewport.ToPixel({0.0f, 0.0f}), (glm::vec2{0.0f, 128.0f}));
    EXPECT_EQ(viewport.ToPixel({25600.0f, 25600.0f}), (glm::vec2{512.0f, 640.0f}));
}

TEST(ViewportTest, CenterOnPutsThePointInTheMiddle)
{
    Viewport viewport({640.0f, 512.0f});
    const glm::vec2 point{1400.0f, 875.0f};

    viewport.CenterOn(point);

    EXPECT_EQ(viewport.ToPixel(point), (glm::vec2{320.0f, 256.0f}));
}
} // namespace
