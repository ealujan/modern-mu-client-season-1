#include "Render/RenderScale.h"

#include "Core/PixelSize.h"

#include <gtest/gtest.h>

// [Video] RenderScale: the share of the window the 3D scene is drawn at, and the size that gives.
namespace
{
using Client::Core::PixelSize;
using Client::Render::IsValidRenderScale;
using Client::Render::IsValidSharpness;
using Client::Render::RcasStops;
using Client::Render::ScaledSize;

TEST(RenderScaleTest, TakesFiftyToOneHundred)
{
    EXPECT_FALSE(IsValidRenderScale(49));
    EXPECT_TRUE(IsValidRenderScale(50));
    EXPECT_TRUE(IsValidRenderScale(75));
    EXPECT_TRUE(IsValidRenderScale(100));
    EXPECT_FALSE(IsValidRenderScale(101));
    EXPECT_FALSE(IsValidRenderScale(0));
}

TEST(RenderScaleTest, ScaledSizeKeepsTheWindowAt100)
{
    EXPECT_EQ(ScaledSize(PixelSize{.width = 1366, .height = 768}, 100), (PixelSize{.width = 1366, .height = 768}));
}

TEST(RenderScaleTest, ScaledSizeRoundsEachSide)
{
    EXPECT_EQ(ScaledSize(PixelSize{.width = 1920, .height = 1080}, 75), (PixelSize{.width = 1440, .height = 810}));
    EXPECT_EQ(ScaledSize(PixelSize{.width = 1920, .height = 1080}, 50), (PixelSize{.width = 960, .height = 540}));
    EXPECT_EQ(ScaledSize(PixelSize{.width = 1366, .height = 768}, 75), (PixelSize{.width = 1025, .height = 576}));
}

TEST(RenderScaleTest, ScaledSizeNeverGoesUnderOne)
{
    EXPECT_EQ(ScaledSize(PixelSize{.width = 1, .height = 1}, 50), (PixelSize{.width = 1, .height = 1}));
}

TEST(RenderScaleTest, ScaledSizeKeepsAnEmptyArea)
{
    EXPECT_EQ(ScaledSize(PixelSize{.width = 0, .height = 0}, 50), (PixelSize{.width = 0, .height = 0}));
}
// [Video] Sharpness, RCAS's strength: 0 (none) to 100, two stops of AMD's scale apart.
TEST(RenderScaleTest, TakesASharpnessOfZeroToOneHundred)
{
    EXPECT_FALSE(IsValidSharpness(-1));
    EXPECT_TRUE(IsValidSharpness(0));
    EXPECT_TRUE(IsValidSharpness(50));
    EXPECT_TRUE(IsValidSharpness(100));
    EXPECT_FALSE(IsValidSharpness(101));
}

TEST(RenderScaleTest, RcasStopsGoFromTwoToZero)
{
    EXPECT_EQ(RcasStops(0), 2.0F);
    EXPECT_EQ(RcasStops(50), 1.0F);
    EXPECT_EQ(RcasStops(100), 0.0F);
}
} // namespace
