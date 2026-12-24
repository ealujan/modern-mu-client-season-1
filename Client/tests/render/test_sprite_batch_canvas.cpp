#include "Render/CanvasScope.h"
#include "Render/SpriteBatch.h"

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/OriginalQuad.h"
#include "Render/QuadCorner.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/TextureSlot.h"

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>

// ADR 0031: the 2D goes through the canvas its piece is on. At a 4:3 size such as 1024 × 768 every canvas is the whole
// screen, bit for bit as Stretch.
namespace
{
using Client::Core::PixelSize;
using Client::Render::Canvas;
using Client::Render::CanvasScope;
using Client::Render::OriginalQuad;
using Client::Render::ScaledQuad;
using Client::Render::SpriteBatch;
using Client::Render::TextureSlot;

constexpr PixelSize Original1024{1024, 768};
constexpr PixelSize Wide1920{1920, 1080};
constexpr TextureSlot Slot{7};

std::uint32_t Bits(float value)
{
    return std::bit_cast<std::uint32_t>(value);
}

// The fan's six vertices are corners 0, 1, 2, 0, 2 and 3.
void ExpectCornersBitForBit(const SpriteBatch& sprites, const Client::Render::QuadCorners& corners)
{
    constexpr std::size_t FanCorners[]{0, 1, 2, 0, 2, 3};
    ASSERT_EQ(sprites.Vertices().size(), std::size(FanCorners));
    for (std::size_t k = 0; k < std::size(FanCorners); ++k)
    {
        SCOPED_TRACE(k);
        EXPECT_EQ(Bits(sprites.Vertices()[k].x), Bits(corners[FanCorners[k]].x));
        EXPECT_EQ(Bits(sprites.Vertices()[k].y), Bits(corners[FanCorners[k]].y));
    }
}

TEST(SpriteBatchCanvas, OriginalLayoutIsBitForBit)
{
    SpriteBatch sprites;
    sprites.Begin(Original1024);
    const OriginalQuad quad = ScaledQuad(Slot, 25.0f, 25.0f, 10.0f, 10.0f);
    {
        const CanvasScope right(sprites, Canvas::Right);
        sprites.Quad(quad);
    }
    ExpectCornersBitForBit(sprites, Client::Render::FanCorners(quad, Original1024));
}

TEST(SpriteBatchCanvas, BeginPutsStretch)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    EXPECT_EQ(sprites.ActiveCanvas().canvas, Canvas::Stretch);
    EXPECT_EQ(sprites.Screen().width, Wide1920.width);
    EXPECT_EQ(sprites.PixelScreen().width, Wide1920.width);
}

// A flush in the middle of the frame empties the batch inside a canvas scope: what follows stays on that canvas.
TEST(SpriteBatchCanvas, RestartKeepsTheScreenAndTheCanvas)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope right(sprites, Canvas::Right);
    sprites.Quad(ScaledQuad(Slot, 630.0f, 0.0f, 10.0f, 10.0f));
    sprites.Restart();
    EXPECT_TRUE(sprites.Vertices().empty());
    EXPECT_TRUE(sprites.Commands().empty());
    EXPECT_EQ(sprites.ActiveCanvas().canvas, Canvas::Right);
    EXPECT_EQ(sprites.Screen().width, 1440);
    EXPECT_EQ(sprites.PixelScreen().width, Wide1920.width);
}

TEST(SpriteBatchCanvas, ACanvasLaysOutOnItsArea)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope right(sprites, Canvas::Right);
    EXPECT_EQ(sprites.Screen().width, 1440);
    EXPECT_EQ(sprites.Screen().height, 1080);
    EXPECT_EQ(sprites.PixelScreen().width, Wide1920.width);
}

TEST(SpriteBatchCanvas, RightCanvasAt16x9)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope right(sprites, Canvas::Right);
    sprites.Quad(ScaledQuad(Slot, 630.0f, 0.0f, 10.0f, 10.0f));
    ASSERT_EQ(sprites.Vertices().size(), 6u);
    // 480 + 630 · 2.25 and 22.5 wide; the top edge at H − 0.
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].x, 1897.5f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].y, 1080.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].x, 1920.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].y, 1057.5f);
}

TEST(SpriteBatchCanvas, PixelQuadsMoveWithTheCanvas)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope center(sprites, Canvas::Center);
    const OriginalQuad quad{.slot = Slot, .x = 100.0f, .y = 50.0f, .width = 30.0f, .height = 20.0f};
    sprites.Quad(quad);
    ASSERT_EQ(sprites.Vertices().size(), 6u);
    // The pixel is the area's: 240 to the right; the area fills the height, so y does not move.
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].x, 340.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].y, 1030.0f);
}

TEST(SpriteBatchCanvas, AnAreaShorterThanTheScreenIsCenteredDown)
{
    SpriteBatch sprites;
    // s = min(2.0, 2.5) = 2: a 1280 × 960 area, 120 rows above and below.
    sprites.Begin(PixelSize{1280, 1200});
    const CanvasScope left(sprites, Canvas::Left);
    sprites.Quad(ScaledQuad(Slot, 0.0f, 0.0f, 10.0f, 10.0f));
    ASSERT_EQ(sprites.Vertices().size(), 6u);
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].x, 0.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].y, 1080.0f);
}

TEST(SpriteBatchCanvas, ScopeRestoresThePrevious)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    {
        const CanvasScope left(sprites, Canvas::Left);
        {
            const CanvasScope right(sprites, Canvas::Right);
            EXPECT_EQ(sprites.ActiveCanvas().canvas, Canvas::Right);
        }
        EXPECT_EQ(sprites.ActiveCanvas().canvas, Canvas::Left);
    }
    EXPECT_EQ(sprites.ActiveCanvas().canvas, Canvas::Stretch);
}

TEST(SpriteBatchCanvas, ColorQuadAndRotatedQuadUseTheCanvas)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope left(sprites, Canvas::Left);
    sprites.ColorQuad(0.0f, 0.0f, 640.0f, 480.0f);
    ASSERT_EQ(sprites.Vertices().size(), 6u);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].x, 1440.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].y, 0.0f);
    sprites.RotatedQuad(Slot, 100.0f, 100.0f, 0.0f, 0.0f, 0.0f);
    ASSERT_EQ(sprites.Vertices().size(), 12u);
    EXPECT_FLOAT_EQ(sprites.Vertices()[6].x, 225.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[6].y, 855.0f);
}

// A grown canvas lays out on its smaller area and draws it magnified: a pixel quad of a window at 1,920 × 1,080 lands
// where 1,024 × 768 puts it, times 1.40625, on the center canvas.
TEST(SpriteBatchCanvas, AGrownCanvasMagnifiesItsPixels)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope center(sprites, Client::Render::ScreenLayout::For(Wide1920).Grown(Canvas::Center));
    EXPECT_EQ(sprites.Screen(), (PixelSize{1024, 768}));
    const OriginalQuad quad{.slot = Slot, .x = 64.0f, .y = 32.0f, .width = 128.0f, .height = 64.0f};
    sprites.Quad(quad);
    ASSERT_EQ(sprites.Vertices().size(), 6u);
    // 240 + 64 · 1.40625 across; 1,080 − 32 · 1.40625 for the top edge.
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].x, 330.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].y, 1035.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].x, 510.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].y, 945.0f);
}

// At 1,024 × 768 a grown canvas is the plain one, bit for bit.
TEST(SpriteBatchCanvas, AGrownCanvasAt1024IsBitForBit)
{
    SpriteBatch sprites;
    sprites.Begin(Original1024);
    const OriginalQuad quad = ScaledQuad(Slot, 25.5f, 13.25f, 10.0f, 10.0f);
    {
        const CanvasScope center(sprites, Client::Render::ScreenLayout::For(Original1024).Grown(Canvas::Center));
        sprites.Quad(quad);
    }
    ExpectCornersBitForBit(sprites, Client::Render::FanCorners(quad, Original1024));
}

TEST(SpriteBatchCanvas, TextPlacesOnTheArea)
{
    SpriteBatch sprites;
    sprites.Begin(Wide1920);
    const CanvasScope right(sprites, Canvas::Right);
    const Client::Render::Text::TextExtent extent{.width = 50, .height = 12};
    const auto pieces = Client::Render::Text::TextPieces(100, 10, extent, sprites.Screen());
    ASSERT_EQ(pieces.size(), 1u);
    sprites.Quad(pieces.front().quad);
    ASSERT_EQ(sprites.Vertices().size(), 6u);
    // 480 + 100 · 2.25 and 10 · 2.25 truncated; the letters keep their pixels.
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].x, 705.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[0].y, 1058.0f);
    EXPECT_FLOAT_EQ(sprites.Vertices()[2].x, 755.0f);
}
} // namespace
