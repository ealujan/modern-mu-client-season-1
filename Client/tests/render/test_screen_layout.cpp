#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <array>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int4.hpp>

// The one layout of ADR 0031 and ADR 0032: every size anchors three canvases, at a scale that stops at MuMain's
// ceilings (decision 10).
namespace
{
using namespace Client::Render;
using Client::Core::PixelSize;
using Client::Tests::ScopedInterfaceScale;

constexpr PixelSize Screen1920x1080{1920, 1080};
constexpr float RoundTrip = 1e-3f;

// ADR 0032: the original's sizes anchor like any other. At 640 × 480 the world keeps the whole width under the windows.
TEST(ScreenLayout, TheOriginalSizesAreAnchored)
{
    const ScreenLayout small = ScreenLayout::For({640, 480});
    EXPECT_EQ(small.WorldViewport(ViewportRect{.width = 450, .height = 432}), glm::ivec4(0, 0, 640, 480));

    const ScreenLayout layout = ScreenLayout::For({1024, 768});
    EXPECT_EQ(layout.CanvasArea(Canvas::Center), (PixelSize{1024, 768}));
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 0);
}

// 5:4 is taller than 4:3: s = 2 and 32 rows of bars above and below the 1,280 × 960 canvases.
TEST(ScreenLayout, FiveFourGetsBarsAboveAndBelow)
{
    const ScreenLayout layout = ScreenLayout::For({1280, 1024});
    EXPECT_EQ(layout.FitScale(), 2.0f);
    EXPECT_EQ(layout.CanvasArea(Canvas::Center), (PixelSize{1280, 960}));
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetY, 32);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 32);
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
    EXPECT_EQ(layout.CanvasArea(Canvas::Center), (PixelSize{533, 400}));
    for (const Canvas canvas : {Canvas::Left, Canvas::Center, Canvas::Right, Canvas::Hud})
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
    EXPECT_EQ(layout.FitScale(), 2.25f);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 240);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 480);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetY, 0);
    EXPECT_EQ(layout.TextWidth(), 1440);
}

TEST(ScreenLayout, AnchoredAt1280x800)
{
    const ScreenLayout layout = ScreenLayout::For({1280, 800});
    EXPECT_EQ(layout.FitScale(), 800.0f / 480.0f);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 106);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 213);
    EXPECT_EQ(layout.TextWidth(), 1067);
}

// Past the ceilings at 5:4: the windows stop at 2.25 and the side ones lie on the bottom, Center stays in the middle.
TEST(ScreenLayout, AnchoredAt1600x1280)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    EXPECT_EQ(layout.FitScale(), 2.5f);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 80);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetY, 100);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetY, 200);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 160);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 200);
    EXPECT_EQ(layout.Transform(Canvas::Hud).area, (PixelSize{1280, 960}));
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetX, 160);
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetY, 320);
}

TEST(ScreenLayout, AnchoredFourThreeModeHasNoOffsets)
{
    const ScreenLayout layout = ScreenLayout::For({1152, 864});
    EXPECT_FLOAT_EQ(layout.FitScale(), 1.8f);
    for (const Canvas canvas : {Canvas::Left, Canvas::Center, Canvas::Right})
    {
        const CanvasTransform transform = layout.Transform(canvas);
        EXPECT_EQ(transform.offsetX, 0);
        EXPECT_EQ(transform.offsetY, 0);
    }
}

// 2048 / 640 rounds up to a float above 3.2: the canvases still start at the edge, not one pixel past it. At 150 % the
// windows' ceiling (3.375) lets them reach the screen's fit.
TEST(ScreenLayout, AScaleRoundedUpLeavesNoNegativeOffset)
{
    const ScopedInterfaceScale scale(150);
    const ScreenLayout layout = ScreenLayout::For({2048, 1536});
    ASSERT_GT(static_cast<double>(layout.WindowsScale()) * ReferenceWidth, 2048.0);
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
    EXPECT_EQ(layout.CanvasArea(Canvas::Center).width, 1067);
    EXPECT_EQ(ScreenLayout::For({1024, 768}).CanvasArea(Canvas::Center).width, 1024);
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

// The world reaches the Hud's bar: at 2x its top is 120 + 432 · 2 = 984, 96 rows above the screen's bottom.
TEST(ScreenLayout, WorldViewport16x9)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    const ViewportRect rect{0, 0, 640, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 1920, 1080));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 96);
}

TEST(ScreenLayout, WorldViewportIgnoresWindowsInAnchored)
{
    const ScreenLayout layout = ScreenLayout::For({2560, 1080});
    const ViewportRect rect{0, 0, 260, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 2560, 1080));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 96);
}

// An uncapped taller screen keeps the 4:3 block's top row: at 150 % 1600 x 1280 has a Hud at s 2.5 and 40 rows
// above it.
TEST(ScreenLayout, WorldViewportStartsAtTheBlocksTop)
{
    const ScopedInterfaceScale scale(150);
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    const ViewportRect rect{0, 0, 640, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 1600, 1240));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 160);
}

// Under a capped Hud on the bottom, the world starts at the screen's top: 1600 x 1280 at 100 % has the Hud at 2x,
// 320 rows down, and its bar's top at 320 + 864.
TEST(ScreenLayout, UnderACappedHudTheWorldStartsAtTheTop)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    const ViewportRect rect{0, 0, 640, 432};
    EXPECT_EQ(layout.WorldViewport(rect), glm::ivec4(0, 0, 1600, 1280));
    EXPECT_EQ(layout.WorldExtensionBelow(rect), 96);
    EXPECT_EQ(ScreenLayout::For({2560, 1440}).WorldViewport(rect), glm::ivec4(0, 0, 2560, 1440));
}

TEST(ScreenLayout, SceneViewportUsesTheFullWidth)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.SceneViewport({0, 25, 640, 430}), glm::ivec4(0, 57, 1920, 967));
}

// A front-end scene's 2D behind and over its pass: the screen's width over the rows the screen fits, as
// SceneViewport, whatever the ceilings do to the center canvas.
TEST(ScreenLayout, SceneSpansTheWidthOverTheFitRows)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1280});
    const CanvasTransform scene = layout.Transform(Canvas::Scene);
    EXPECT_EQ(scene.canvas, Canvas::Scene);
    EXPECT_EQ(scene.area, (PixelSize{1600, 1200}));
    EXPECT_EQ(scene.offsetX, 0);
    EXPECT_EQ(scene.offsetY, 40);
    EXPECT_EQ(scene.Y(25.0f), 102.5f);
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
    EXPECT_EQ(ScreenLayout::For({2560, 1440}).WindowGrowth(), 1.40625f);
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

// Decision 10 (MuMain's ceilings): at 1080p the Hud stops at 2x on the bottom edge, the windows and letters at 2.25x.
TEST(ScreenLayout, At1080pTheHudStopsAtTwiceOnTheBottom)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.FitScale(), 2.25f);
    EXPECT_EQ(layout.WindowsScale(), 2.25f);
    EXPECT_EQ(layout.HudScale(), 2.0f);
    const CanvasTransform hud = layout.Transform(Canvas::Hud);
    EXPECT_EQ(hud.canvas, Canvas::Hud);
    EXPECT_EQ(hud.area, (PixelSize{1280, 960}));
    EXPECT_EQ(hud.offsetX, 320);
    EXPECT_EQ(hud.offsetY, 120);
    EXPECT_EQ(layout.Transform(Canvas::Right).area, (PixelSize{1440, 1080}));
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 480);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 0);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 240);
    EXPECT_EQ(layout.TextWidth(), 1440);
}

// 115 % lifts the Hud's ceiling to 2.3, past what 1080p fits: today's interface.
TEST(ScreenLayout, At1080pAnd115PercentTheHudIsAsBefore)
{
    const ScopedInterfaceScale scale(115);
    const CanvasTransform hud = ScreenLayout::For(Screen1920x1080).Transform(Canvas::Hud);
    EXPECT_EQ(hud.area, (PixelSize{1440, 1080}));
    EXPECT_EQ(hud.offsetX, 240);
    EXPECT_EQ(hud.offsetY, 0);
}

// 75 %: the windows at 1.6875, on the bottom at the sides and in the middle at the center; the Hud at 1.5.
TEST(ScreenLayout, At75PercentEverythingShrinks)
{
    const ScopedInterfaceScale scale(75);
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.WindowsScale(), 1.6875f);
    EXPECT_EQ(layout.Transform(Canvas::Right).area, (PixelSize{1080, 810}));
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 840);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 270);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 420);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetY, 135);
    EXPECT_EQ(layout.Transform(Canvas::Hud).area, (PixelSize{960, 720}));
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetX, 480);
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetY, 360);
    EXPECT_EQ(layout.TextWidth(), 1080);
}

// Past 1080p the interface keeps 1080p's sizes: the sides and the Hud on the bottom, Center in the middle.
TEST(ScreenLayout, At1440pTheCappedCanvasesLieOnTheBottom)
{
    const ScreenLayout layout = ScreenLayout::For({2560, 1440});
    const CanvasTransform right = layout.Transform(Canvas::Right);
    EXPECT_EQ(right.area, (PixelSize{1440, 1080}));
    EXPECT_EQ(right.offsetX, 1120);
    EXPECT_EQ(right.offsetY, 360);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::Left).offsetY, 360);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 560);
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetY, 180);
    const CanvasTransform hud = layout.Transform(Canvas::Hud);
    EXPECT_EQ(hud.area, (PixelSize{1280, 960}));
    EXPECT_EQ(hud.offsetX, 640);
    EXPECT_EQ(hud.offsetY, 480);
    EXPECT_EQ(layout.TextWidth(), 1440);
}

// 150 % at 1440p: both ceilings reach the fit (3.375 and 3), so nothing is capped.
TEST(ScreenLayout, At1440pAnd150PercentNothingIsCapped)
{
    const ScopedInterfaceScale scale(150);
    const ScreenLayout layout = ScreenLayout::For({2560, 1440});
    EXPECT_EQ(layout.Transform(Canvas::Right).area, (PixelSize{1920, 1440}));
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 640);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 0);
    EXPECT_EQ(layout.Transform(Canvas::Hud).area, (PixelSize{1920, 1440}));
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetX, 320);
    EXPECT_EQ(layout.Transform(Canvas::Hud).offsetY, 0);
}

// What caches by the screen compares layouts: another interface size at the same size is another layout...
TEST(ScreenLayout, AnotherInterfaceSizeIsAnotherLayout)
{
    EXPECT_NE(ScreenLayout::For(Screen1920x1080, 100), ScreenLayout::For(Screen1920x1080, 150));
}

// ...unless the screen's fit caps both alike: from 115 % 1080p lays everything out at the fit.
TEST(ScreenLayout, InterfaceSizesTheFitCapsAlikeAreOneLayout)
{
    EXPECT_EQ(ScreenLayout::For(Screen1920x1080, 115), ScreenLayout::For(Screen1920x1080, 150));
}

TEST(ScreenLayout, AnotherSizeIsAnotherLayout)
{
    EXPECT_NE(ScreenLayout::For({1600, 900}, 100), ScreenLayout::For(Screen1920x1080, 100));
}

// Under the ceilings (s 1.5) every canvas lies as before them, the Hud as Center.
TEST(ScreenLayout, BelowTheCeilingsNothingMoves)
{
    const ScreenLayout layout = ScreenLayout::For({1280, 720});
    EXPECT_EQ(layout.WindowsScale(), 1.5f);
    EXPECT_EQ(layout.HudScale(), 1.5f);
    CanvasTransform hud = layout.Transform(Canvas::Hud);
    hud.canvas = Canvas::Center;
    EXPECT_EQ(hud, layout.Transform(Canvas::Center));
    EXPECT_EQ(layout.Transform(Canvas::Center).area, (PixelSize{960, 720}));
    EXPECT_EQ(layout.Transform(Canvas::Center).offsetX, 160);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetX, 320);
    EXPECT_EQ(layout.Transform(Canvas::Right).offsetY, 0);
}

// The front end's 3D keeps the rows the screen fits past the ceilings.
TEST(ScreenLayout, TheSceneKeepsTheFitRowsPastTheCeilings)
{
    const ScreenLayout layout = ScreenLayout::For({2560, 1440});
    EXPECT_EQ(layout.Transform(Canvas::Scene).area, (PixelSize{2560, 1440}));
    EXPECT_EQ(layout.SceneViewport({0, 0, 640, 480}), glm::ivec4(0, 0, 2560, 1440));
    EXPECT_EQ(ScreenLayout::For(Screen1920x1080).SceneViewport({0, 25, 640, 430}), glm::ivec4(0, 57, 1920, 967));
}

// The code that switches on the width reads the canvas it draws on, capped at 1,024.
TEST(ScreenLayout, SwitchScreenReadsItsCanvas)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.SwitchScreen(Canvas::Hud), (PixelSize{1024, 960}));
    EXPECT_EQ(layout.SwitchScreen(Canvas::Right), (PixelSize{1024, 1080}));
    EXPECT_EQ(layout.CanvasArea(Canvas::Hud), (PixelSize{1280, 960}));
}

TEST(ScreenLayout, RoundTripOnTheHud)
{
    const CanvasTransform hud = ScreenLayout::For({2560, 1440}).Transform(Canvas::Hud);
    EXPECT_EQ(hud.X(0.0f), 640.0f);
    EXPECT_EQ(hud.Y(480.0f), 1440.0f);
    const glm::vec2 back = hud.ToReference({hud.X(321.0f), hud.Y(455.0f)});
    EXPECT_NEAR(back.x, 321.0f, RoundTrip);
    EXPECT_NEAR(back.y, 455.0f, RoundTrip);
}

constexpr ViewportRect TheGameWorld{0, 0, 640, 432};

// The world's picture runs from WorldViewport's top row to the Hud's row 432: its reference rows lie on it at one scale
// both ways, centered across, so the mouse on the pixel the hero is drawn at reads 0x59b1c2's (320, 180).
TEST(ScreenLayout, TheWorldTransformFollowsThePictureRows)
{
    const CanvasTransform world = ScreenLayout::For(Screen1920x1080).WorldTransform(TheGameWorld);
    EXPECT_NEAR(world.Y(0.0f), 0.0f, 0.5f);
    EXPECT_NEAR(world.Y(432.0f), 984.0f, 1.0f);
    EXPECT_NEAR(world.X(320.0f), 960.0f, 0.5f);
    const glm::vec2 hero = world.ToReference({960.0f, 410.0f});
    EXPECT_NEAR(hero.x, 320.0f, 0.5f);
    EXPECT_NEAR(hero.y, 180.0f, 0.5f);
}

TEST(ScreenLayout, At1440pTheWorldTransformReachesTheBar)
{
    const ScreenLayout layout = ScreenLayout::For({2560, 1440});
    const CanvasTransform world = layout.WorldTransform(TheGameWorld);
    EXPECT_NEAR(world.Y(0.0f), 0.0f, 0.5f);
    EXPECT_NEAR(world.Y(432.0f), static_cast<float>(1440 - layout.WorldExtensionBelow(TheGameWorld)), 1.0f);
    EXPECT_NEAR(world.X(320.0f), 1280.0f, 0.5f);
}

TEST(ScreenLayout, BelowTheHudCeilingTheWorldTransformIsTheHud)
{
    for (const PixelSize screen :
         {PixelSize{640, 480}, PixelSize{1024, 768}, PixelSize{1280, 720}, PixelSize{1280, 1024}})
    {
        const ScreenLayout layout = ScreenLayout::For(screen);
        const CanvasTransform world = layout.WorldTransform(TheGameWorld);
        const CanvasTransform hud = layout.Transform(Canvas::Hud);
        EXPECT_EQ(world.area, hud.area) << screen.width;
        EXPECT_EQ(world.offsetX, hud.offsetX) << screen.width;
        EXPECT_EQ(world.offsetY, hud.offsetY) << screen.width;
    }
}

// The pieces the original pins to the screen's top edge (the target's name, the scores, the status icons, the arrows'
// column) draw on the top variants: their canvas with its top row on the screen's top row, as MuMain draws what lies
// over the world from the window's top. At 1080p only the Hud lies on the bottom.
TEST(ScreenLayout, At1080pTheHudsTopPiecesStayOnTheScreensTop)
{
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    const CanvasTransform top = layout.Transform(Canvas::HudTop);
    EXPECT_EQ(top.canvas, Canvas::HudTop);
    EXPECT_EQ(top.area, (PixelSize{1280, 960}));
    EXPECT_EQ(top.offsetX, 320);
    EXPECT_EQ(top.offsetY, 0);
}

TEST(ScreenLayout, At75PercentTheSidesTopPiecesStayOnTheScreensTop)
{
    const ScopedInterfaceScale scale(75);
    const ScreenLayout layout = ScreenLayout::For(Screen1920x1080);
    EXPECT_EQ(layout.Transform(Canvas::LeftTop).area, (PixelSize{1080, 810}));
    EXPECT_EQ(layout.Transform(Canvas::LeftTop).offsetX, 0);
    EXPECT_EQ(layout.Transform(Canvas::LeftTop).offsetY, 0);
    EXPECT_EQ(layout.Transform(Canvas::RightTop).offsetX, 840);
    EXPECT_EQ(layout.Transform(Canvas::RightTop).offsetY, 0);
    EXPECT_EQ(layout.Transform(Canvas::HudTop).offsetX, 480);
    EXPECT_EQ(layout.Transform(Canvas::HudTop).offsetY, 0);
}

TEST(ScreenLayout, At1440pTheTopPiecesStayOnTheScreensTop)
{
    const ScreenLayout layout = ScreenLayout::For({2560, 1440});
    EXPECT_EQ(layout.Transform(Canvas::RightTop).area, (PixelSize{1440, 1080}));
    EXPECT_EQ(layout.Transform(Canvas::RightTop).offsetX, 1120);
    EXPECT_EQ(layout.Transform(Canvas::RightTop).offsetY, 0);
    EXPECT_EQ(layout.Transform(Canvas::HudTop).offsetX, 640);
    EXPECT_EQ(layout.Transform(Canvas::HudTop).offsetY, 0);
}

// Where a canvas does not lie on the bottom its top variant is the same canvas: 5:4 keeps its bars above and below.
TEST(ScreenLayout, OffTheBottomATopVariantIsItsCanvas)
{
    struct Variant
    {
        Canvas top;
        Canvas canvas;
    };
    constexpr std::array<Variant, 3> Variants{
        {{Canvas::HudTop, Canvas::Hud}, {Canvas::LeftTop, Canvas::Left}, {Canvas::RightTop, Canvas::Right}}};
    for (const PixelSize screen : {PixelSize{640, 480}, PixelSize{1280, 720}, PixelSize{1280, 1024}, Screen1920x1080})
    {
        const ScreenLayout layout = ScreenLayout::For(screen);
        for (const Variant variant : Variants)
        {
            if (variant.canvas == Canvas::Hud && screen == Screen1920x1080)
                continue;
            CanvasTransform top = layout.Transform(variant.top);
            top.canvas = variant.canvas;
            EXPECT_EQ(top, layout.Transform(variant.canvas)) << screen.width << " × " << screen.height;
        }
    }
}
} // namespace
