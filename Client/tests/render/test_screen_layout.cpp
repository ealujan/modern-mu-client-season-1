#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
#include "Platform/Resolution.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int4.hpp>

#include <bit>
#include <cstdint>

// The two layouts of ADR 0031: the original's five sizes stretch as main.exe, any other size anchors three canvases
// at one scale.
namespace
{
using namespace Client::Render;
using Client::Core::PixelSize;

constexpr PixelSize Screen1920x1080{1920, 1080};
constexpr float RoundTrip = 1e-3f;

TEST(ScreenLayout, OriginalSizesAreOriginal)
{
    for (const auto [width, height] : Client::Platform::OriginalResolutions)
        EXPECT_EQ(ScreenLayout::For({width, height}).Kind(), LayoutKind::Original) << width << " x " << height;
}

TEST(ScreenLayout, BelowReferenceIsOriginal)
{
    EXPECT_EQ(ScreenLayout::For({600, 400}).Kind(), LayoutKind::Original);
    EXPECT_EQ(ScreenLayout::For({1920, 400}).Kind(), LayoutKind::Original);
}

TEST(ScreenLayout, AnchoredAt1920x1080)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    ASSERT_EQ(layout.Kind(), LayoutKind::Anchored);
    EXPECT_EQ(layout.Scale(), 2.25f);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 240);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 480);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetY, 0);
    EXPECT_EQ(layout.TextWidth(), 1440);
}

TEST(ScreenLayout, AnchoredAt1280x800)
{
    const ScreenLayout layout = ScreenLayout::For({1280, 800});
    ASSERT_EQ(layout.Kind(), LayoutKind::Anchored);
    EXPECT_EQ(layout.Scale(), 800.0f / 480.0f);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 106);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 213);
    EXPECT_EQ(layout.TextWidth(), 1067);
}

TEST(ScreenLayout, AnchoredAt1600x1280)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    ASSERT_EQ(layout.Kind(), LayoutKind::Anchored);
    EXPECT_EQ(layout.Scale(), 2.5f);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetY, 40);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 40);
}

TEST(ScreenLayout, AnchoredFourThreeModeHasNoOffsets)
{
    const ScreenLayout layout = ScreenLayout::For({1152, 864});
    ASSERT_EQ(layout.Kind(), LayoutKind::Anchored);
    EXPECT_FLOAT_EQ(layout.Scale(), 1.8f);
    for (const Canvas canvas : {Canvas::Left, Canvas::Center, Canvas::Right})
    {
        const CanvasTransform transform = layout.Transform(canvas);
        EXPECT_EQ(transform.offsetX, 0);
        EXPECT_EQ(transform.offsetY, 0);
    }
}

// 2048 / 640 rounds up to a float above 3.2: the canvases still start at the edge, not one pixel past it.
TEST(ScreenLayout, AScaleRoundedUpLeavesNoNegativeOffset)
{
    const ScreenLayout layout = ScreenLayout::For({2048, 1536});
    ASSERT_GT(static_cast<double>(layout.Scale()) * ReferenceWidth, 2048.0);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 0);
}

TEST(ScreenLayout, StretchIsScaleXBitForBit)
{
    constexpr PixelSize Screen1024x768{1024, 768};
    const ScreenLayout layout = ScreenLayout::For(Screen1024x768);
    for (const Canvas canvas : {Canvas::Stretch, Canvas::Left, Canvas::Center, Canvas::Right, Canvas::Projected})
    {
        const CanvasTransform transform = layout.Transform(canvas);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(transform.X(25.0f)),
                  std::bit_cast<std::uint32_t>(ScaleX(25.0f, Screen1024x768)));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(transform.Y(25.0f)),
                  std::bit_cast<std::uint32_t>(ScaleY(25.0f, Screen1024x768)));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(transform.Width(25.0f)),
                  std::bit_cast<std::uint32_t>(ScaleX(25.0f, Screen1024x768)));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(transform.Height(25.0f)),
                  std::bit_cast<std::uint32_t>(ScaleY(25.0f, Screen1024x768)));
    }
}

TEST(ScreenLayout, RoundTripOnTheRightCanvas)
{
    const CanvasTransform right = ScreenLayout::For(Screen1920x1080).Transform(Canvas::Right);
    EXPECT_EQ(right.X(631.0f), 1899.75f);
    const glm::vec2 back = right.ToReference({right.X(631.0f), right.Y(240.0f)});
    EXPECT_NEAR(back.x, 631.0f, RoundTrip);
    EXPECT_NEAR(back.y, 240.0f, RoundTrip);
}

// What comes from the world keeps the original's ratios: its boxes are measured from its text with them.
TEST(ScreenLayout, ProjectedIsStretch)
{
    const CanvasTransform projected = ScreenLayout::For(Screen1920x1080).Transform(Canvas::Projected);
    EXPECT_EQ(projected.X(320.0f), 960.0f);
    EXPECT_EQ(projected.Width(10.0f), 30.0f);
    EXPECT_FLOAT_EQ(projected.Height(10.0f), 22.5f);
    EXPECT_EQ(projected.area.width, Screen1920x1080.width);
}

TEST(ScreenLayout, TheThreeCanvasesShareOneArea)
{
    const ScreenLayout layout = ScreenLayout::For({1280, 800});
    for (const Canvas canvas : {Canvas::Left, Canvas::Center, Canvas::Right})
    {
        EXPECT_EQ(layout.Transform(canvas).area.width, 1067);
        EXPECT_EQ(layout.Transform(canvas).area.height, 800);
    }
    EXPECT_EQ(layout.CanvasArea().width, 1067);
    EXPECT_EQ(ScreenLayout::For({1024, 768}).CanvasArea().width, 1024);
}

// One window open (0x5bb8d0's 450): the windows on Right leave the world free up to Right's 450, and the middle of 450
// on Center is the middle of that.
TEST(ScreenLayout, CenterCentersOnTheWorldTheWindowsLeave)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    const CanvasTransform center = layout.Transform(Canvas::Center);
    const CanvasTransform right = layout.Transform(Canvas::Right);
    EXPECT_EQ(center.X(225.0f), right.X(450.0f) / 2.0f);
}

TEST(ScreenLayout, WorldViewportOriginalMatchesMakePass3D)
{
    for (const auto& size : Client::Platform::OriginalResolutions)
    {
        const PixelSize screen{size.width, size.height};
        const ScreenLayout layout = ScreenLayout::For(screen);
        for (const int width : {640, 450, 260})
        {
            const ViewportRect rect{0, 0, width, 432};
            EXPECT_EQ(layout.WorldViewport(rect), MakePass3D(screen, rect, Camera3D{}).viewport);
            EXPECT_EQ(layout.WorldExtensionBelow(rect), 0);
            EXPECT_EQ(layout.SceneViewport(rect), ScaledViewport(screen, rect));
            EXPECT_EQ(layout.PanelViewport(Canvas::Right, rect), ScaledViewport(screen, rect));
        }
    }
}

TEST(ScreenLayout, WorldViewport16x9)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    const ViewportRect rect{0, 0, 640, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 1920, 1080));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 108);
}

TEST(ScreenLayout, WorldViewportIgnoresWindowsInAnchored)
{
    const ScreenLayout layout = ScreenLayout::For({2560, 1080});
    const ViewportRect rect{0, 0, 260, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 2560, 1080));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 108);
}

// A taller anchored screen keeps the 4:3 block's top row: 1600 x 1280 has s 2.5 and 40 rows above it.
TEST(ScreenLayout, WorldViewportStartsAtTheBlocksTop)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    const ViewportRect rect{0, 0, 640, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 1600, 1240));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 160);
}

TEST(ScreenLayout, SceneViewportUsesTheFullWidth)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.SceneViewport({0, 25, 640, 430}), glm::ivec4(0, 57, 1920, 967));
}

// A front-end scene's 2D behind and over its pass: the screen's width over the center canvas's rows, as SceneViewport.
TEST(ScreenLayout, SceneSpansTheWidthOverTheCenterRows)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    const CanvasTransform scene = layout.Transform(Canvas::Scene);
    const CanvasTransform center = layout.Transform(Canvas::Center);
    EXPECT_EQ(scene.canvas, Canvas::Scene);
    EXPECT_EQ(scene.area, (PixelSize{1600, 1200}));
    EXPECT_EQ(scene.offsetX, 0);
    EXPECT_EQ(scene.offsetY, center.offsetY);
    EXPECT_EQ(scene.Y(25.0f), center.Y(25.0f));
    EXPECT_EQ(scene.X(640.0f), 1600.0f);
    EXPECT_EQ(ScreenLayout::For({1024, 768}).Transform(Canvas::Scene).canvas, Canvas::Stretch);
}

// The items' 3D in a window on the right canvas: 480 + x · 2.25, rows from the top.
TEST(ScreenLayout, PanelViewportOnTheRightCanvas)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.PanelViewport(Canvas::Right, {450, 100, 20, 40}), glm::ivec4(1492, 765, 45, 90));
}
} // namespace
