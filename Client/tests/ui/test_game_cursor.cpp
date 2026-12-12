#include "Ui/GameCursor.h"

#include "Core/PixelPoint.h"
#include "Core/PixelSize.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/OriginalQuad.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>

// Client::Ui: the game cursor (0x5ac2d0), with the WndProc mouse (0x4b358f).
namespace
{
using Client::Core::PixelSize;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Render::BlendMode;
using Client::Render::Canvas;
using Client::Render::Color;
using Client::Render::OriginalQuad;
using Client::Render::SpriteBatch;
using Client::Render::TextureSlot;
using Client::Ui::CursorQuad;
using Client::Ui::CursorWidthScale;
using Client::Ui::DrawGameCursor;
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

// 0x5ac7da: Interface\Cursor.tga (slot 2), 24 × 24 at (x − 2, y − 2), scaled in size and position, whole
// (0, 0, 1, 1) and without alpha.
TEST(GameCursorTest, TheCursorIsTheSlot2Around)
{
    const OriginalQuad quad = CursorQuad(Point{320, 240}, false);

    EXPECT_EQ(quad.slot, (TextureSlot{2}));
    EXPECT_EQ(quad.x, 318.0f);
    EXPECT_EQ(quad.y, 238.0f);
    EXPECT_EQ(quad.width, 24.0f);
    EXPECT_EQ(quad.height, 24.0f);
    EXPECT_EQ(quad.u, 0.0f);
    EXPECT_EQ(quad.v, 0.0f);
    EXPECT_EQ(quad.du, 1.0f);
    EXPECT_EQ(quad.dv, 1.0f);
    EXPECT_TRUE(quad.scaleSize);
    EXPECT_TRUE(quad.scalePosition);
    EXPECT_EQ(quad.alpha, 0.0f);
}

// 0x5ac76e: with the left button down (0x7d36874), Interface\CursorPush.tga (slot 3), at the same place.
TEST(GameCursorTest, WithTheLeftButtonDownItIsTheSlot3)
{
    const OriginalQuad quad = CursorQuad(Point{0, 1}, true);

    EXPECT_EQ(quad.slot, (TextureSlot{3}));
    EXPECT_EQ(quad.x, -2.0f);
    EXPECT_EQ(quad.y, -1.0f);
}

// 0x620a00(1) and glColor3f(1, 1, 1) before the quad: the normal blend with the alpha test and white, overriding what
// the UI left. In 1024 × 768 the cursor is 38.4 × 38.4 and its top corner is at (508.8, 768 − 380.8).
TEST(GameCursorTest, TheCursorIsDrawnWhiteWithTheNormalBlend)
{
    InputState input;
    Client::Tests::MoveMouse(input, 512, 384);
    Client::Tests::PressLeft(input);
    SpriteBatch sprites;
    sprites.Begin(Screen1024);
    sprites.SetBlend(BlendMode::Additive);
    sprites.SetColor(Color{0.8f, 0.7f, 0.6f, 1.0f});

    DrawGameCursor(sprites, input, Screen1024);

    ASSERT_EQ(sprites.Commands().size(), 1u);
    const auto& command = sprites.Commands().back();
    EXPECT_EQ(command.texture, (TextureSlot{3}));
    EXPECT_EQ(command.blend, BlendMode::Alpha);
    EXPECT_TRUE(command.alphaTest);
    ASSERT_EQ(command.vertexCount, 6u);
    float left = 1e9f;
    float right = -1e9f;
    float bottom = 1e9f;
    float top = -1e9f;
    for (const auto& vertex : sprites.Vertices())
    {
        EXPECT_EQ(vertex.color, Color{});
        left = std::min(left, vertex.x);
        right = std::max(right, vertex.x);
        bottom = std::min(bottom, vertex.y);
        top = std::max(top, vertex.y);
    }
    EXPECT_FLOAT_EQ(left, 508.8f);
    EXPECT_FLOAT_EQ(right - left, 38.4f);
    EXPECT_FLOAT_EQ(top, 768.0f - 380.8f);
    EXPECT_FLOAT_EQ(top - bottom, 38.4f);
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
    constexpr PixelSize Screen1080{1920, 1080};
    InputState input;
    Client::Tests::MoveMouse(input, 960, 540);
    SpriteBatch sprites;
    sprites.Begin(Screen1080);

    DrawGameCursor(sprites, input, Screen1080);

    float left = 1e9f;
    float right = -1e9f;
    float bottom = 1e9f;
    float top = -1e9f;
    for (const auto& vertex : sprites.Vertices())
    {
        left = std::min(left, vertex.x);
        right = std::max(right, vertex.x);
        bottom = std::min(bottom, vertex.y);
        top = std::max(top, vertex.y);
    }
    EXPECT_FLOAT_EQ(left, 955.5f);
    EXPECT_FLOAT_EQ(right - left, 54.0f);
    EXPECT_FLOAT_EQ(top, 1080.0f - 535.5f);
    EXPECT_FLOAT_EQ(top - bottom, 54.0f);
}
} // namespace
