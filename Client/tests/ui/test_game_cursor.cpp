#include "Ui/CursorView.h"
#include "Ui/GameCursor.h"

#include "Core/PixelPoint.h"
#include "Core/PixelSize.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Ui/Widget.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <limits>

// Client::Ui: the game cursor (0x5ac2d0), with the WndProc mouse (0x4b358f).
namespace
{
using Client::Core::PixelSize;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Render::Canvas;
using Client::Ui::CursorWidthScale;
using Client::Ui::MouseInReferenceUnits;
using Client::Ui::MousePixelOverTheWorld;
using Client::Ui::Point;

constexpr PixelSize Screen1024{1024, 768};

// LOWORD · 640 / W and HIWORD · 480 / H, in unsigned integers: the whole pixel, and the division truncates.
TEST(GameCursorTest, TheMouseOfTheWndProcIsIn640x480)
{
    InputState input;
    input.Apply(InputEvent{.kind = InputEvent::Kind::Motion, .x = 512.75f, .y = 384.5f});
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{320, 240}));

    Client::Tests::MoveMouse(input, 1023, 767);
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{639, 479}));

    Client::Tests::MoveMouse(input, 3, 5);
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{1, 3}));
}

// ADR 0031: at a 4:3 size (s = 1.6, no offsets) every canvas reads the same mouse as the WndProc's integer division.
TEST(GameCursorTest, AtAFourThreeSizeEveryCanvasReadsTheSameMouse)
{
    InputState input;
    Client::Tests::MoveMouse(input, 513, 385);
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Screen1024);
    for (const Canvas canvas :
         {Canvas::Left, Canvas::Center, Canvas::Right, Canvas::Stretch, Canvas::Projected, Canvas::Hud})
    {
        SCOPED_TRACE(static_cast<int>(canvas));
        EXPECT_EQ(MouseInReferenceUnits(input, layout, canvas), (Point{320, 240}));
    }
}

// The hero turns to the mouse over the world's picture (ADR 0031 decision 10): at 1080p the pixel the hero is drawn at
// reads 0x59b1c2's (320, 180), where the Hud, 120 rows down at 2×, reads it 35 rows higher.
TEST(GameCursorTest, OverTheWorldTheMouseReadsThePictureRows)
{
    InputState input;
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(PixelSize{1920, 1080});
    Client::Tests::MoveMouse(input, 960, 410);
    EXPECT_EQ(MouseInReferenceUnits(input, layout.WorldTransform({0, 0, 640, 432})), (Point{320, 180}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Hud), (Point{320, 145}));
}

// ADR 0031: on a wide screen each canvas reads the mouse on its 1440 × 1080 area, 0, 240 or 480 pixels from the left,
// rounding down past its edges; the whole-screen ones keep the integer division.
TEST(GameCursorTest, OnAWideScreenEachCanvasReadsItsArea)
{
    InputState input;
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(PixelSize{1920, 1080});
    Client::Tests::MoveMouse(input, 1900, 540);
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Right), (Point{631, 240}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Center), (Point{737, 240}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Left), (Point{844, 240}));
    Client::Tests::MoveMouse(input, 100, 1050);
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Left), (Point{44, 466}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Center), (Point{-63, 466}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Right), (Point{-169, 466}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Stretch), (Point{33, 466}));
    EXPECT_EQ(MouseInReferenceUnits(input, layout, Canvas::Projected), (Point{33, 466}));
}

// The world's ray reads the pixel itself, whatever the screen: at 1,024 × 768 too, not the 640 × 480 round trip's
// pixel.
TEST(GameCursorTest, TheWorldReadsThePixelItself)
{
    InputState input;
    Client::Tests::MoveMouse(input, 1001, 777);
    EXPECT_EQ(MousePixelOverTheWorld(input), (Client::Core::PixelPoint{1001, 777}));
    Client::Tests::MoveMouse(input, 513, 385);
    EXPECT_EQ(MousePixelOverTheWorld(input), (Client::Core::PixelPoint{513, 385}));
}

// Unclamped (Q-C47): past the edge it keeps going, and a negative one is a large LOWORD. The original does not get the
// mouse outside the window (it does not capture it); MuRet does, with a button down (08, P-C27 g).
TEST(GameCursorTest, TheMouseOfTheWndProcIsNotClamped)
{
    InputState input;
    Client::Tests::MoveMouse(input, 2000, 1000);
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{1250, 625}));

    Client::Tests::MoveMouse(input, -1, -2);
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{65535 * 640 / 1024, 65534 * 480 / 768}));

    // −0.5 is pixel −1, not 0.
    input.Apply(InputEvent{.kind = InputEvent::Kind::Motion, .x = -0.5f, .y = 0.5f});
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{65535 * 640 / 1024, 0}));
}

// An empty screen has no canvas area to divide by: every canvas reads the origin.
TEST(GameCursorTest, AnEmptyScreenReadsTheOrigin)
{
    InputState input;
    Client::Tests::MoveMouse(input, 100, 100);
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(PixelSize{0, 0});
    for (const Canvas canvas :
         {Canvas::Left, Canvas::Center, Canvas::Right, Canvas::Scene, Canvas::Stretch, Canvas::Projected, Canvas::Hud})
    {
        SCOPED_TRACE(static_cast<int>(canvas));
        EXPECT_EQ(MouseInReferenceUnits(input, layout, canvas), (Point{0, 0}));
    }
}

// What is not a number places nothing, and an empty screen does not divide.
TEST(GameCursorTest, ANanMouseOrAnEmptyScreenIsZero)
{
    InputState input;
    input.Apply(InputEvent{.kind = InputEvent::Kind::Motion,
                           .x = std::numeric_limits<float>::quiet_NaN(),
                           .y = std::numeric_limits<float>::infinity()});
    EXPECT_EQ(MouseInReferenceUnits(input, Screen1024), (Point{0, 0}));

    Client::Tests::MoveMouse(input, 100, 100);
    EXPECT_EQ(MouseInReferenceUnits(input, PixelSize{0, 0}), (Point{0, 0}));
}

// 0x5ac7da: 24 × 24 at (x − 2, y − 2), Interface\Cursor.tga; 0x5ac76e: with the left button down (0x7d36874),
// Interface\CursorPush.tga at the same place.
TEST(GameCursorTest, TheFrontEndsCursorIsAtTheMouseAndPushedWithTheButton)
{
    InputState input;
    Client::Tests::MoveMouse(input, 512, 384);
    const Client::Ui::CursorView up = Client::Ui::FrontEndCursorOf(input, Screen1024);
    EXPECT_EQ(up.kind, Client::Ui::CursorKind::Normal);
    EXPECT_EQ(up.left, 318.0f);
    EXPECT_EQ(up.top, 238.0f);
    EXPECT_EQ(up.width, 24.0f);

    Client::Tests::PressLeft(input);
    const Client::Ui::CursorView down = Client::Ui::FrontEndCursorOf(input, Screen1024);
    EXPECT_EQ(down.kind, Client::Ui::CursorKind::Pressed);
    EXPECT_EQ(down.left, up.left);
    EXPECT_EQ(down.top, up.top);
}

// MuRet: a screen wider (or narrower) than 4:3 draws the cursor square (Emanuel, 2026-12-11), its width and hot spot's
// x times (H / 480) / (W / 640); on a 4:3 screen that is exactly 1 and the quad is the original's.
TEST(GameCursorTest, TheWidthScaleIsOneOnlyAt4By3)
{
    for (const PixelSize screen :
         {PixelSize{640, 480}, PixelSize{800, 600}, Screen1024, PixelSize{1280, 960}, PixelSize{1600, 1200}})
        EXPECT_EQ(CursorWidthScale(screen), 1.0f) << screen.width;
    EXPECT_EQ(CursorWidthScale(PixelSize{1920, 1080}), 0.75f);
    EXPECT_EQ(CursorWidthScale(PixelSize{0, 0}), 1.0f) << "an empty screen places nothing";
}

// At 1920 × 1080 the mouse at (960, 540) is (320, 240): the cursor 18 × 24 units at (318.5, 238), 54 × 54 pixels.
TEST(GameCursorTest, OnAWideScreenTheCursorStaysSquare)
{
    InputState input;
    Client::Tests::MoveMouse(input, 960, 540);

    const Client::Ui::CursorView view = Client::Ui::FrontEndCursorOf(input, PixelSize{1920, 1080});

    EXPECT_EQ(view.left, 318.5f);
    EXPECT_EQ(view.top, 238.0f);
    EXPECT_EQ(view.width, 18.0f);
}
} // namespace
