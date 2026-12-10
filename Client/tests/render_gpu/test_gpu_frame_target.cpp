#include "Render/Gpu/GpuFrameTarget.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuScreenReader.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/OriginalQuad.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GpuTestContext.h"
#include "support/RecordingSink.h"
#include "support/TestSquares.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// The expected pixels are GlFrameTargetTest's, GlSpriteRendererTest's and GlModelRendererTest's for the same draws:
// both backends must draw the same frame.
namespace Client::Render::Gpu
{
namespace
{
using Data::Textures::LoadedTexture;
using Data::Textures::PixelFormat;
using Data::Textures::Texture;

struct Rgb
{
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;

    friend bool operator==(const Rgb&, const Rgb&) = default;
};

// For GoogleTest's messages: (r, g, b).
void PrintTo(const Rgb& color, std::ostream* out)
{
    *out << "(" << int{color.red} << ", " << int{color.green} << ", " << int{color.blue} << ")";
}

using Cells = std::vector<std::optional<Rgb>>;

constexpr Rgb Black{0, 0, 0};
constexpr Rgb White{255, 255, 255};
constexpr Rgb Red{255, 0, 0};
constexpr Rgb Green{0, 255, 0};
constexpr Rgb Blue{0, 0, 255};
constexpr Rgb Yellow{255, 255, 0};

constexpr TextureSlot WhiteSlot{0x1};
constexpr TextureSlot SlotSeven{0x7};
constexpr TextureSlot MissingSlot{0x2a};
constexpr int Side = 64;
constexpr auto SideF = static_cast<float>(Side);
constexpr float Half = SideF / 2.0f;
constexpr std::size_t RgbBytes = 3;
constexpr std::uint8_t OpaqueByte = 255;
constexpr auto FrameClock = std::chrono::milliseconds{40};

constexpr Color RedColor{.red = 1.0f, .green = 0.0f, .blue = 0.0f};
constexpr Color GreenColor{.red = 0.0f, .green = 1.0f, .blue = 0.0f};

LoadedTexture OnePixel(TextureSlot slot, Rgb color)
{
    return LoadedTexture{slot.value,
                         {},
                         Texture{.width = 1,
                                 .height = 1,
                                 .textureWidth = 1,
                                 .textureHeight = 1,
                                 .format = PixelFormat::Rgba,
                                 .pixels = {color.red, color.green, color.blue, OpaqueByte}}};
}

// A pixel quad without flags: [left, right) × [bottom, top) with y up, which in the original's space (y from the top)
// starts at H − top.
OriginalQuad PixelQuad(TextureSlot slot, float left, float bottom, float right, float top, float screenHeight = SideF)
{
    return OriginalQuad{
        .slot = slot, .x = left, .y = screenHeight - top, .width = right - left, .height = top - bottom};
}

// The color of the rectangle [x0, x1) × [y0, y1) of an RGB picture read from the bottom row, if it is a single one.
std::optional<Rgb> UniformColor(const std::vector<std::uint8_t>& pixels, int width, int x0, int y0, int x1, int y1)
{
    const auto at = [&](int x, int y)
    {
        const std::size_t index =
            (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * RgbBytes;
        return Rgb{pixels[index], pixels[index + 1], pixels[index + 2]};
    };
    const Rgb first = at(x0, y0);
    for (int y = y0; y < y1; ++y)
    {
        for (int x = x0; x < x1; ++x)
        {
            if (!(at(x, y) == first))
            {
                return std::nullopt;
            }
        }
    }
    return first;
}

// The color of each cell of a `columns` × `rows` grid over the picture, seen as a screen: the top row first.
Cells UniformCells(const std::vector<std::uint8_t>& pixels, Core::PixelSize size, int columns, int rows)
{
    const int cellWidth = size.width / columns;
    const int cellHeight = size.height / rows;
    Cells cells;
    for (int row = 0; row < rows; ++row)
    {
        const int y0 = (rows - 1 - row) * cellHeight;
        for (int column = 0; column < columns; ++column)
        {
            const int x0 = column * cellWidth;
            cells.push_back(UniformColor(pixels, size.width, x0, y0, x0 + cellWidth, y0 + cellHeight));
        }
    }
    return cells;
}

// 8-bit blending rounds as the driver likes: each channel within one of the computed value.
void ExpectNear(const std::optional<Rgb>& cell, Rgb expected)
{
    ASSERT_TRUE(cell.has_value());
    const auto withinOne = [](std::uint8_t actual, std::uint8_t wanted) { return std::abs(actual - wanted) <= 1; };
    EXPECT_TRUE(withinOne(cell->red, expected.red) && withinOne(cell->green, expected.green) &&
                withinOne(cell->blue, expected.blue))
        << ::testing::PrintToString(*cell) << " contra " << ::testing::PrintToString(expected);
}

class GpuFrameTargetTest : public Tests::GpuWindowTest
{
protected:
    void SetUp() override
    {
        GpuWindowTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        GpuDeviceOptions options;
        options.validation = true;
        options.vsync = Platform::VSyncMode::Off;
        m_device = OpenDevice(options);
        if (m_device == nullptr)
        {
            return;
        }
        Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> table = GpuTextureTable::Create(*m_device);
        ASSERT_TRUE(table.HasValue()) << table.Error();
        m_textures = std::move(table).Value();
        Load(OnePixel(WhiteSlot, White));
        auto target =
            GpuFrameTarget::Create(*m_device, *m_textures, Fonts(), [this] { return m_screen; }, m_clock, m_log);
        ASSERT_TRUE(target.HasValue()) << target.Error();
        m_target = std::move(target).Value();
    }

    // The frame target dies before the table, whose samplers its queue may hold, and both before the device.
    void TearDown() override
    {
        m_target.reset();
        m_textures.reset();
        m_device.reset();
        GpuWindowTest::TearDown();
    }

    void Load(const LoadedTexture& texture)
    {
        const std::array loaded{texture};
        const Core::Expected<void, std::string> result = m_textures->Load(loaded);
        ASSERT_TRUE(result.HasValue()) << result.Error();
    }

    // The fake rasterizer, with letters an eighth of the width wide.
    static Frame::RasterizerFactory Fonts()
    {
        return [](const ScreenLayout& layout) -> Core::Expected<std::unique_ptr<Text::IGlyphRasterizer>, std::string>
        {
            return std::unique_ptr<Text::IGlyphRasterizer>(
                std::make_unique<Tests::FakeGlyphRasterizer>(layout.Screen().width / 8, 8));
        };
    }

    // What the frame drew, read back as a grid of cells over the drawing area.
    [[nodiscard]] Cells ReadCells(int columns, int rows)
    {
        Core::Expected<std::vector<std::uint8_t>, std::string> pixels = m_target->ReadBack(m_screen);
        EXPECT_TRUE(pixels.HasValue()) << (pixels.HasValue() ? "" : pixels.Error());
        if (!pixels.HasValue())
        {
            return {};
        }
        return UniformCells(pixels.Value(), m_screen, columns, rows);
    }

    [[nodiscard]] bool LoggedAnError() const
    {
        return std::ranges::find(m_sink.levels, Core::LogLevel::Error) != m_sink.levels.end();
    }

    std::unique_ptr<GpuDevice> m_device;
    std::unique_ptr<GpuTextureTable> m_textures;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Platform::Sdl::SdlClock m_clock;
    Core::PixelSize m_screen{Side, Side};
    std::unique_ptr<GpuFrameTarget> m_target;
};

TEST_F(GpuFrameTargetTest, ClearsToTheBackground)
{
    m_target->SetBackground({0.2f, 0.4f, 0.6f});

    m_target->BeginFrame(FrameClock);
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 2), Cells(4, Rgb{51, 102, 153}));
}

TEST_F(GpuFrameTargetTest, ClearsToTheNewBackgroundOfTheNextFrame)
{
    m_target->SetBackground({0.2f, 0.4f, 0.6f});
    m_target->BeginFrame(FrameClock);
    m_target->Present();

    m_target->SetBackground({0.6f, 0.4f, 0.2f});
    m_target->BeginFrame(FrameClock);
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 2), Cells(4, Rgb{153, 102, 51}));
}

// GlSpriteRendererTest.AdditiveAddsAndAlphaBlends, and the opaque blend: blue at alpha 0.2 covers the red as it is.
TEST_F(GpuFrameTargetTest, DrawsASpriteInEachBlend)
{
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.sprites.SetColor(RedColor);
    canvas.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, SideF, SideF));
    canvas.sprites.SetBlend(BlendMode::Additive);
    canvas.sprites.SetColor(Color{.red = 0.0f, .green = 1.0f, .blue = 0.0f, .alpha = 0.6f});
    canvas.sprites.Quad(PixelQuad(WhiteSlot, 0, Half, Half, SideF));
    canvas.sprites.SetBlend(BlendMode::Alpha);
    canvas.sprites.SetColor(Color{.red = 0.0f, .green = 0.0f, .blue = 1.0f, .alpha = 0.6f});
    canvas.sprites.Quad(PixelQuad(WhiteSlot, Half, Half, SideF, SideF));
    canvas.sprites.SetBlend(BlendMode::Opaque);
    canvas.sprites.SetColor(Color{.red = 0.0f, .green = 0.0f, .blue = 1.0f, .alpha = 0.2f});
    canvas.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, Half, Half));
    m_target->Present();

    const Cells cells = ReadCells(2, 2);
    ASSERT_EQ(cells.size(), 4U);
    EXPECT_EQ(cells[0], Yellow);
    ExpectNear(cells[1], Rgb{102, 0, 153});
    EXPECT_EQ(cells[2], Blue);
    EXPECT_EQ(cells[3], Red);
}

// GlModelRendererTest.DrawsATriangleWithDepth under GlFrameTargetTest.TheEndOfTheModelsDrawsThePassAndTheTwoDGoesOver:
// red at 5 covers green at 20 drawn after it, and the 2D goes over both.
TEST_F(GpuFrameTargetTest, DrawsModelsWithDepth)
{
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.models.Begin(Tests::TestPass(m_screen));
    Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, 5.0f, RedColor);
    Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, 20.0f, GreenColor);
    canvas.flushModels();
    canvas.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, Half, SideF));
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 1), (Cells{White, Red}));
}

// GlModelRendererTest.APassThatClearsTheDepthDrawsOverTheOneBefore: the green at 20 of a pass that clears the depth
// covers the red at 5 of the pass before.
TEST_F(GpuFrameTargetTest, ClearsDepthBetweenPasses)
{
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.models.Begin(Tests::TestPass(m_screen));
    Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, 5.0f, RedColor);
    canvas.flushModels();
    Pass3D clearing = Tests::TestPass(m_screen);
    clearing.clearDepth = true;
    canvas.models.Begin(clearing);
    Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, 20.0f, GreenColor);
    canvas.flushModels();
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 2), Cells(4, Green));
}

// GlModelRendererTest.UsesTheViewportOfThePass: GL's viewport counts from the bottom, so the top-left rectangle of
// 640 × 480 fills the top-left quarter.
TEST_F(GpuFrameTargetTest, UsesTheViewportOfThePass)
{
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.models.Begin(Tests::TestPass(m_screen, ViewportRect{0, 0, 320, 240}));
    Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, 10.0f, RedColor);
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 2), (Cells{Red, Black, Black, Black}));
}

// A discarded frame is not presented, and what it queued never reaches the next one.
TEST_F(GpuFrameTargetTest, DiscardDrawsNothing)
{
    Frame::SceneCanvas& discarded = m_target->BeginFrame(FrameClock);
    discarded.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, SideF, SideF));
    discarded.flushSprites();
    m_target->Discard();

    m_target->BeginFrame(FrameClock);
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 2), Cells(4, Black));
    EXPECT_EQ(m_target->TakeCounts().frames, 1U);
}

// The screenshot's order (Screenshots::AfterTheDraw): the 2D is flushed, the screen read, and the frame goes on drawing
// over what it read.
TEST_F(GpuFrameTargetTest, ReadsTheScreenMidFrameAndGoesOn)
{
    GpuScreenReader reader(*m_target, m_log);
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, Half, SideF));
    canvas.flushSprites();

    const std::vector<std::uint8_t> midFrame = reader.ReadTheScreen(m_screen);
    canvas.sprites.SetColor(RedColor);
    canvas.sprites.Quad(PixelQuad(WhiteSlot, Half, 0, SideF, SideF));
    m_target->Present();
    const std::vector<std::uint8_t> presented = reader.ReadTheScreen(m_screen);

    ASSERT_EQ(midFrame.size(), static_cast<std::size_t>(Side) * Side * RgbBytes);
    EXPECT_EQ(UniformCells(midFrame, m_screen, 2, 1), (Cells{White, Black}));
    ASSERT_EQ(presented.size(), midFrame.size());
    EXPECT_EQ(UniformCells(presented, m_screen, 2, 1), (Cells{White, Red}));
}

// The text cache replaces a slot mid-frame: the draw queued before keeps the old texture.
TEST_F(GpuFrameTargetTest, KeepsAReplacedTextureForTheDrawsBeforeIt)
{
    Load(OnePixel(SlotSeven, Red));
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.sprites.Quad(PixelQuad(SlotSeven, 0, 0, Half, SideF));
    canvas.flushSprites();

    Load(OnePixel(SlotSeven, Green));
    canvas.sprites.Quad(PixelQuad(SlotSeven, Half, 0, SideF, SideF));
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 1), (Cells{Red, Green}));
}

// A minimized window has a 0 × 0 drawing area: its frame is dropped without an error, and the next one draws.
TEST_F(GpuFrameTargetTest, DropsAFrameWithoutADrawingArea)
{
    m_screen = Core::PixelSize{0, 0};
    Frame::SceneCanvas& minimized = m_target->BeginFrame(FrameClock);
    minimized.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, SideF, SideF));
    m_target->Present();
    EXPECT_FALSE(LoggedAnError());

    m_screen = Core::PixelSize{Side, Side};
    Frame::SceneCanvas& restored = m_target->BeginFrame(FrameClock);
    restored.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, SideF, SideF));
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 2), Cells(4, White));
    EXPECT_FALSE(LoggedAnError());
}

// GlSpriteRendererTest.TheScreenIsWidthByHeight's point for the frame: a 96 × 48 area after a 64 × 64 one gets its own
// textures, viewport and projection.
TEST_F(GpuFrameTargetTest, FollowsTheDrawingArea)
{
    Frame::SceneCanvas& square = m_target->BeginFrame(FrameClock);
    square.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, SideF, SideF));
    m_target->Present();
    ASSERT_EQ(ReadCells(1, 1), Cells(1, White));

    constexpr Core::PixelSize Wide{96, 48};
    constexpr auto WideHeight = static_cast<float>(Wide.height);
    m_screen = Wide;
    Frame::SceneCanvas& wide = m_target->BeginFrame(FrameClock);
    wide.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, static_cast<float>(Wide.width) / 2.0f, WideHeight, WideHeight));
    m_target->Present();

    EXPECT_EQ(ReadCells(2, 1), (Cells{White, Black}));
}

// Ten stripes six pixels wide after a frame of one quad: the vertex buffers grow and every stripe is drawn.
TEST_F(GpuFrameTargetTest, GrowsTheRingForALargerFrame)
{
    constexpr int Stripes = 10;
    constexpr int StripeWidth = 6;
    Frame::SceneCanvas& small = m_target->BeginFrame(FrameClock);
    small.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, Half, Half));
    m_target->Present();

    Frame::SceneCanvas& large = m_target->BeginFrame(FrameClock);
    for (int stripe = 0; stripe < Stripes; ++stripe)
    {
        const auto left = static_cast<float>(stripe * StripeWidth);
        large.sprites.Quad(PixelQuad(WhiteSlot, left, 0, left + StripeWidth, SideF));
    }
    m_target->Present();

    Core::Expected<std::vector<std::uint8_t>, std::string> pixels = m_target->ReadBack(m_screen);
    ASSERT_TRUE(pixels.HasValue()) << pixels.Error();
    constexpr int Drawn = Stripes * StripeWidth;
    EXPECT_EQ(UniformColor(pixels.Value(), Side, 0, 0, Drawn, Side), White);
    EXPECT_EQ(UniformColor(pixels.Value(), Side, Drawn, 0, Side, Side), Black);
}

// GlSpriteRendererTest.AMissingSlotIsWarnedOnce and GlModelRenderer's warning: once per slot and kind, with the GL
// renderers' texts.
TEST_F(GpuFrameTargetTest, WarnsOnceForAMissingSlot)
{
    for (int frame = 0; frame < 2; ++frame)
    {
        Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
        canvas.models.Begin(Tests::TestPass(m_screen));
        Tests::AddSquare(canvas.models, ModelDrawState{MissingSlot, ModelBlend::Opaque, true}, 5.0f, RedColor);
        canvas.flushModels();
        canvas.sprites.Quad(PixelQuad(MissingSlot, 0, 0, SideF, SideF));
        m_target->Present();
    }

    EXPECT_EQ(m_sink.lines, (std::vector<std::string>{
                                "[warning] el slot 0x2a no tiene textura: lo que lo usa sale sin textura (Q-C29)",
                                "[warning] el slot 0x2a no tiene textura: lo que lo usa no se dibuja"}));
}

// GlFrameTargetTest.CountsWhatTheFramesSentToGl, with the draws after merging: two flushes of the same quad state are
// one draw. The present time is the swapchain's wait and the submit; SDL GPU has no GPU timer.
TEST_F(GpuFrameTargetTest, CountsTheFrame)
{
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.models.Begin(Tests::TestPass(m_screen));
    Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, 1.1f, RedColor);
    canvas.flushModels();
    canvas.sprites.Quad(PixelQuad(WhiteSlot, 0, 0, Half, SideF));
    canvas.flushSprites();
    canvas.sprites.Quad(PixelQuad(WhiteSlot, Half, 0, SideF, SideF));
    m_target->Present();
    m_target->BeginFrame(FrameClock);
    m_target->Present();

    const Frame::FrameCounts counts = m_target->TakeCounts();

    EXPECT_EQ(counts.frames, 2U);
    EXPECT_EQ(counts.modelFlushes, 1U);
    EXPECT_EQ(counts.modelVertices, 6U);
    EXPECT_EQ(counts.modelDraws, 1U);
    EXPECT_EQ(counts.spriteFlushes, 2U);
    EXPECT_EQ(counts.spriteVertices, 12U);
    EXPECT_EQ(counts.spriteDraws, 1U);
    EXPECT_GT(counts.presentTime, Core::Duration::zero());
    EXPECT_EQ(counts.gpuTime, Core::Duration::zero());
    EXPECT_EQ(counts.gpuTimedFrames, 0U);
    EXPECT_EQ(m_target->TakeCounts().frames, 0U);
}
} // namespace
} // namespace Client::Render::Gpu
