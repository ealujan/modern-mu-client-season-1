#include "Ui/Widget.h"

#include "Core/PixelSize.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Assets/SceneTextures.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>

namespace
{
using Client::Assets::TextureBufferSize;
using Client::Core::PixelSize;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Render::Canvas;
using Client::Render::CanvasTransform;
using Client::Render::ScreenLayout;
using Client::Render::SpriteBatch;
using Client::Render::TextureSlot;
using Client::Ui::MouseInPixels;
using Client::Ui::PixelImage;
using Client::Ui::Point;
using Client::Ui::Rect;

constexpr PixelSize Screen640{640, 480};

// The mouse arrives in framebuffer pixels, with a fraction; the UI uses the pixel, like the original's WM_MOUSEMOVE
// lParam.
TEST(WidgetTest, TheMouseIsTheWholePixel)
{
    InputState input;
    input.Apply(InputEvent{.kind = InputEvent::Kind::Motion, .x = 12.75f, .y = 40.25f});

    EXPECT_EQ(MouseInPixels(input, Screen640), (Point{12, 40}));
}

// 0x640940: the new UI's position stays inside the window, 0 to W − 1 and 0 to H − 1. With the mouse captured, SDL
// gives negatives or values past the edge.
TEST(WidgetTest, TheMouseIsClampedToTheWindow)
{
    InputState input;
    Client::Tests::MoveMouse(input, -5, 700);
    EXPECT_EQ(MouseInPixels(input, Screen640), (Point{0, 479}));

    Client::Tests::MoveMouse(input, 900, -1);
    EXPECT_EQ(MouseInPixels(input, Screen640), (Point{639, 0}));
}

TEST(WidgetTest, ANanMouseIsZero)
{
    InputState input;
    input.Apply(InputEvent{.kind = InputEvent::Kind::Motion,
                           .x = std::numeric_limits<float>::quiet_NaN(),
                           .y = std::numeric_limits<float>::infinity()});

    EXPECT_EQ(MouseInPixels(input, Screen640), (Point{0, 479}));
}

// On the center canvas of 1,920 × 1,080 (240 to 1,680): the pixel from its corner, clamped to its area, which is the
// windows' screen.
TEST(WidgetTest, OnACanvasTheMouseIsReadFromItsCorner)
{
    const CanvasTransform center = ScreenLayout::For({1920, 1080}).Transform(Canvas::Center);
    InputState input;
    Client::Tests::MoveMouse(input, 250, 30);
    EXPECT_EQ(MouseInPixels(input, center), (Point{10, 30}));

    Client::Tests::MoveMouse(input, 100, 1100);
    EXPECT_EQ(MouseInPixels(input, center), (Point{0, 1079}));
    Client::Tests::MoveMouse(input, 1900, 5);
    EXPECT_EQ(MouseInPixels(input, center), (Point{1439, 5}));
}

// On a grown canvas the mouse is a pixel of its smaller area: 1,024 × 768's at 1,920 × 1,080.
TEST(WidgetTest, OnAGrownCanvasTheMouseIsAPixelOfItsArea)
{
    const CanvasTransform grown = ScreenLayout::For({1920, 1080}).Grown(Canvas::Center);
    InputState input;
    Client::Tests::MoveMouse(input, 330, 45);
    EXPECT_EQ(MouseInPixels(input, grown), (Point{64, 32}));
    Client::Tests::MoveMouse(input, 1900, 1079);
    EXPECT_EQ(MouseInPixels(input, grown), (Point{1023, 767}));
}

// On the whole screen, the canvas reads as the screen does.
TEST(WidgetTest, OnTheWholeScreenTheCanvasMouseIsTheScreens)
{
    InputState input;
    Client::Tests::MoveMouse(input, -5, 700);
    EXPECT_EQ(MouseInPixels(input, CanvasTransform{.screen = Screen640, .area = Screen640}), (Point{0, 479}));
}

// A full-screen window's darkening covers the whole window from any canvas, and the canvas stays.
TEST(WidgetTest, TheDarkeningCoversTheWholeScreen)
{
    SpriteBatch batch;
    batch.Begin({1920, 1080});
    const CanvasTransform center = ScreenLayout::For({1920, 1080}).Transform(Canvas::Center);
    batch.SetCanvas(center);

    Client::Ui::DarkenTheWholeScreen(batch, 0.5f);

    ASSERT_EQ(batch.Vertices().size(), 6u);
    float left = 1e9f;
    float right = -1e9f;
    float bottom = 1e9f;
    float top = -1e9f;
    for (const Client::Render::SpriteVertex& vertex : batch.Vertices())
    {
        left = std::min(left, vertex.x);
        right = std::max(right, vertex.x);
        bottom = std::min(bottom, vertex.y);
        top = std::max(top, vertex.y);
        EXPECT_EQ(vertex.color.alpha, 0.5f);
    }
    EXPECT_EQ(left, 0.0f);
    EXPECT_EQ(right, 1920.0f);
    EXPECT_EQ(bottom, 0.0f);
    EXPECT_EQ(top, 1080.0f);
    EXPECT_EQ(batch.ActiveCanvas(), center);
}

// Like PtInRect: the left and top edges belong to the rectangle; the right and bottom ones do not.
TEST(WidgetTest, ARectHasItsLeftAndTopEdges)
{
    const Rect rect{.x = 10, .y = 20, .width = 5, .height = 3};

    EXPECT_TRUE(rect.Contains(Point{10, 20}));
    EXPECT_TRUE(rect.Contains(Point{14, 22}));
    EXPECT_FALSE(rect.Contains(Point{15, 22}));
    EXPECT_FALSE(rect.Contains(Point{14, 23}));
    EXPECT_FALSE(rect.Contains(Point{9, 20}));
    EXPECT_FALSE(rect.Contains(Point{10, 19}));
}

TEST(WidgetTest, APixelImageHasItsSlotAndItsBuffer)
{
    const auto image = PixelImage(TextureSlot{0x13}, Rect{.x = 155, .y = 156, .width = 329, .height = 245},
                                  TextureBufferSize{512, 256});

    ASSERT_TRUE(image.slot.has_value());
    EXPECT_EQ(*image.slot, TextureSlot{0x13});
    EXPECT_EQ(image.x, 155);
    EXPECT_EQ(image.y, 156);
    EXPECT_EQ(image.width, 329);
    EXPECT_EQ(image.height, 245);
    EXPECT_EQ(image.textureWidth, 512.0f);
    EXPECT_EQ(image.textureHeight, 256.0f);
    EXPECT_EQ(image.scaleX, 1.0f);
    EXPECT_EQ(image.scaleY, 1.0f);
    EXPECT_FALSE(image.frameTop.has_value());
}
} // namespace
