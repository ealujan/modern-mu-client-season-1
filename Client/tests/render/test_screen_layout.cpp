#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int4.hpp>

// The one layout of ADR 0031 and ADR 0032: every size anchors three canvases at one scale.
namespace
{
using namespace Client::Render;
using Client::Core::PixelSize;

constexpr PixelSize Screen1920x1080{1920, 1080};
constexpr float RoundTrip = 1e-3f;

// ADR 0032: the original's sizes anchor like any other. At 640 × 480 the world keeps the whole width under the windows.
TEST(ScreenLayout, TheOriginalSizesAreAnchored)
{
    const ScreenLayout small = ScreenLayout::For({640, 480});
    EXPECT_EQ(small.WorldViewport(ViewportRect{.width = 450, .height = 432}), glm::ivec4(0, 0, 640, 480));

    const ScreenLayout layout = ScreenLayout::For({1024, 768});
    EXPECT_EQ(layout.CanvasArea(), (PixelSize{1024, 768}));
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 0);
}

// 5:4 is taller than 4:3: s = 2 and 32 rows of bars above and below the 1,280 × 960 canvases.
TEST(ScreenLayout, FiveFourGetsBarsAboveAndBelow)
{
    const ScreenLayout layout = ScreenLayout::For({1280, 1024});
    EXPECT_EQ(layout.Scale(), 2.0f);
    EXPECT_EQ(layout.CanvasArea(), (PixelSize{1280, 960}));
    const CanvasTransform center = layout.Transform(Canvas::Center);
    EXPECT_EQ(center.X(320.0f), 640.0f);
    EXPECT_EQ(center.Y(0.0f), 32.0f);
    // The click: the middle of the top edge of the picture is the reference's (320, 0).
    const glm::vec2 click = center.ToReference({640.0f, 32.0f});
    EXPECT_FLOAT_EQ(click.x, 320.0f);
    EXPECT_FLOAT_EQ(click.y, 0.0f);
}

// Below 640 × 480 the canvases shrink with s = 400 / 480 and still fit the screen.
TEST(ScreenLayout, BelowTheReferenceShrinks)
{
    const ScreenLayout layout = ScreenLayout::For({600, 400});
    EXPECT_EQ(layout.CanvasArea(), (PixelSize{533, 400}));
    for (const Canvas canvas : {Canvas::Left, Canvas::Center, Canvas::Right})
    {
        const CanvasTransform transform = layout.Transform(canvas);
        EXPECT_LE(transform.area.width, 600);
        EXPECT_LE(transform.area.height, 400);
        EXPECT_GE(transform.offsetX, 0);
        EXPECT_GE(transform.offsetY, 0);
        EXPECT_LE(transform.offsetX + transform.area.width, 600);
        EXPECT_LE(transform.offsetY + transform.area.height, 400);
    }
}

TEST(ScreenLayout, AnchoredAt1920x1080)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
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
    EXPECT_EQ(layout.Scale(), 800.0f / 480.0f);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 106);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 213);
    EXPECT_EQ(layout.TextWidth(), 1067);
}

TEST(ScreenLayout, AnchoredAt1600x1280)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    EXPECT_EQ(layout.Scale(), 2.5f);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetY, 40);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 40);
}

TEST(ScreenLayout, AnchoredFourThreeModeHasNoOffsets)
{
    const ScreenLayout layout = ScreenLayout::For({1152, 864});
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

// The game's center 2D lies as Center until the interface's ceiling gives Hud its own scale.
TEST(ScreenLayout, HudLiesAsCenterAtEverySize)
{
    for (const PixelSize screen :
         {PixelSize{640, 480}, PixelSize{1280, 720}, Screen1920x1080, PixelSize{1280, 1024}, PixelSize{2560, 1440}})
    {
        const ScreenLayout layout = ScreenLayout::For(screen);
        CanvasTransform hud = layout.Transform(Canvas::Hud);
        EXPECT_EQ(hud.canvas, Canvas::Hud);
        hud.canvas = Canvas::Center;
        EXPECT_EQ(hud, layout.Transform(Canvas::Center));
    }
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
    EXPECT_EQ(ScreenLayout::For({1024, 768}).Transform(Canvas::Scene).canvas, Canvas::Scene);
}

// The items' 3D in a window on the right canvas: 480 + x · 2.25, rows from the top.
TEST(ScreenLayout, PanelViewportOnTheRightCanvas)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.PanelViewport(Canvas::Right, {450, 100, 20, 40}), glm::ivec4(1492, 765, 45, 90));
}

// The windows drawn in pixels grow as the letters do past an area 1,024 wide, and not below it.
TEST(ScreenLayout, WindowsGrowWithTheLettersPast1024)
{
    EXPECT_EQ(ScreenLayout::For({640, 480}).WindowGrowth(), 1.0f);
    EXPECT_EQ(ScreenLayout::For({1024, 768}).WindowGrowth(), 1.0f);
    EXPECT_EQ(ScreenLayout::For({1366, 768}).WindowGrowth(), 1.0f);
    EXPECT_EQ(ScreenLayout::For({1280, 720}).WindowGrowth(), 1.0f);
    EXPECT_EQ(ScreenLayout::For({1600, 900}).WindowGrowth(), 1.171875f);
    EXPECT_EQ(ScreenLayout::For(Screen1920x1080).WindowGrowth(), 1.40625f);
    EXPECT_EQ(ScreenLayout::For({2560, 1440}).WindowGrowth(), 1.875f);
}

// At 1,920 × 1,080 a grown center canvas lays out on 1,024 × 768, as at that size, and lands on the center canvas.
TEST(ScreenLayout, AGrownCanvasLaysOutAt1024x768)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    const CanvasTransform center = layout.Transform(Canvas::Center);
    const CanvasTransform grown = layout.Grown(Canvas::Center);
    EXPECT_EQ(grown.canvas, Canvas::Center);
    EXPECT_EQ(grown.area, (PixelSize{1024, 768}));
    EXPECT_EQ(grown.magnification, 1.40625f);
    EXPECT_EQ(grown.offsetX, center.offsetX);
    EXPECT_EQ(grown.offsetY, center.offsetY);
    EXPECT_FLOAT_EQ(grown.X(640.0f), center.X(640.0f));
    EXPECT_FLOAT_EQ(grown.Y(480.0f), center.Y(480.0f));
    EXPECT_EQ(grown.GlShift(), center.GlShift());
    EXPECT_EQ(grown.AtDrawnSize(), center);
    const glm::vec2 corner = grown.ToReference({1680.0f, 1080.0f});
    EXPECT_NEAR(corner.x, 640.0f, RoundTrip);
    EXPECT_NEAR(corner.y, 480.0f, RoundTrip);
}

// Where the letters do not grow, a grown canvas is the canvas.
TEST(ScreenLayout, BelowTheGrowthAGrownCanvasIsTheCanvas)
{
    for (const PixelSize screen : {PixelSize{640, 480}, PixelSize{1024, 768}, PixelSize{1280, 720}})
    {
        const ScreenLayout layout = ScreenLayout::For(screen);
        EXPECT_EQ(layout.Grown(Canvas::Center), layout.Transform(Canvas::Center));
        EXPECT_EQ(layout.Grown(Canvas::Projected), layout.Transform(Canvas::Projected));
    }
}

// A 3D picture inside a grown window: its rectangle through the grown canvas lands where the center canvas puts it.
TEST(ScreenLayout, PanelViewportThroughAGrownCanvas)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    const ViewportRect rect{200, 100, 80, 120};
    EXPECT_EQ(layout.PanelViewport(layout.Grown(Canvas::Center), rect), layout.PanelViewport(Canvas::Center, rect));
}
} // namespace
