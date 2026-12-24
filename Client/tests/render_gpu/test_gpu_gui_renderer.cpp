#include "Render/Gpu/GpuFrameTarget.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/RenderScale.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GpuTestContext.h"
#include "support/GuiBlendCases.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <ostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// GlGuiRendererTest's cases on SDL GPU, through the frame target: the GUI's commands are queued at flushGui and drawn
// in the frame's replay.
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

void PrintTo(const Rgb& color, std::ostream* out)
{
    *out << "(" << int{color.red} << ", " << int{color.green} << ", " << int{color.blue} << ")";
}

constexpr Rgb Black{0, 0, 0};
constexpr Rgb Red{255, 0, 0};
constexpr Rgb White{255, 255, 255};

constexpr int Side = 64;
constexpr std::size_t RgbBytes = 3;
constexpr auto FrameClock = std::chrono::milliseconds{40};
constexpr TextureSlot WhiteSlot{0x1};
constexpr TextureSlot QuadrantsSlot = FirstGuiImageTextureSlot;
// Two past the quadrants: the slot right after them stays empty for the missing texture's case.
constexpr TextureSlot AlphaColumnsSlot{static_cast<std::uint16_t>(QuadrantsSlot.value + 2)};

// A vertex color from its bytes, over 255 as the GUI read them before its colors were floats.
constexpr glm::vec4 Pack(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
{
    constexpr float MaxByte = 255.0f;
    return {static_cast<float>(red) / MaxByte, static_cast<float>(green) / MaxByte, static_cast<float>(blue) / MaxByte,
            static_cast<float>(alpha) / MaxByte};
}

constexpr glm::vec4 PremultipliedRed = Pack(255, 0, 0, 255);

LoadedTexture WhitePixel()
{
    return LoadedTexture{WhiteSlot.value,
                         {},
                         Texture{.width = 1,
                                 .height = 1,
                                 .textureWidth = 1,
                                 .textureHeight = 1,
                                 .format = PixelFormat::Rgba,
                                 .pixels = {255, 255, 255, 255}}};
}

// A 2 x 2 texture with four distinct opaque texels, row 0 (the top) first: top left, top right, bottom left, bottom
// right.
LoadedTexture Quadrants()
{
    return LoadedTexture{
        QuadrantsSlot.value,
        {},
        Texture{.width = 2,
                .height = 2,
                .textureWidth = 2,
                .textureHeight = 2,
                .format = PixelFormat::Rgba,
                .pixels = {200, 100, 50, 255, 50, 200, 100, 255, 100, 50, 200, 255, 250, 250, 50, 255}}};
}

// Two triangles covering [left, right) x [top, bottom), in pixels from the top left.
GuiMeshId AddRectangle(GuiDrawList& list, float left, float top, float right, float bottom, glm::vec4 color)
{
    return list.AddMesh({{{left, top}, color, {0, 0}},
                         {{right, top}, color, {1, 0}},
                         {{right, bottom}, color, {1, 1}},
                         {{left, bottom}, color, {0, 1}}},
                        {0, 1, 2, 0, 2, 3});
}

GuiDrawCommand Command(GuiMeshId mesh, glm::vec2 translation = {}, std::optional<GuiScissor> scissor = std::nullopt)
{
    GuiDrawCommand command;
    command.mesh = mesh;
    command.translation = translation;
    command.scissor = scissor;
    return command;
}

// What the pixel (x, y), counted from the top left, holds in a picture read from the bottom row.
Rgb PixelAt(const std::vector<std::uint8_t>& pixels, int x, int y)
{
    const std::size_t row = static_cast<std::size_t>(Side - 1 - y);
    const std::size_t index = (row * static_cast<std::size_t>(Side) + static_cast<std::size_t>(x)) * RgbBytes;
    return Rgb{pixels[index], pixels[index + 1], pixels[index + 2]};
}

// 8-bit blending rounds as the driver likes: each channel within one of the computed value.
void ExpectNear(Rgb actual, Rgb expected)
{
    const auto withinOne = [](std::uint8_t a, std::uint8_t b) { return std::abs(a - b) <= 1; };
    EXPECT_TRUE(withinOne(actual.red, expected.red) && withinOne(actual.green, expected.green) &&
                withinOne(actual.blue, expected.blue))
        << ::testing::PrintToString(actual) << " contra " << ::testing::PrintToString(expected);
}

class GpuGuiRendererTest : public Tests::GpuWindowTest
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
        const std::array loaded{WhitePixel(), Quadrants(), Tests::AlphaColumns(AlphaColumnsSlot)};
        const Core::Expected<void, std::string> result = m_textures->Load(loaded);
        ASSERT_TRUE(result.HasValue()) << result.Error();
        MakeTarget(MaxRenderScalePercent);
    }

    void MakeTarget(int percent)
    {
        m_target.reset();
        auto target = GpuFrameTarget::Create(
            *m_device, *m_textures,
            [](const ScreenLayout& layout) -> Core::Expected<std::unique_ptr<Text::IGlyphRasterizer>, std::string>
            {
                return std::unique_ptr<Text::IGlyphRasterizer>(
                    std::make_unique<Tests::FakeGlyphRasterizer>(layout.Screen().width / 8, 8));
            },
            [this] { return m_screen; }, m_clock, m_log, percent);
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

    // The frame drawn so far, as RGB rows from the bottom one.
    std::vector<std::uint8_t> ReadPixels()
    {
        Core::Expected<std::vector<std::uint8_t>, std::string> pixels = m_target->ReadBack(m_screen);
        EXPECT_TRUE(pixels.HasValue()) << (pixels.HasValue() ? "" : pixels.Error());
        return pixels.HasValue() ? std::move(pixels).Value() : std::vector<std::uint8_t>{};
    }

    // A frame whose only drawing is what `fill` puts in the GUI's list, flushed at the GUI's point.
    std::vector<std::uint8_t> DrawList(const std::function<void(GuiDrawList&)>& fill)
    {
        Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
        fill(canvas.gui);
        canvas.flushGui();
        m_target->Present();
        return ReadPixels();
    }

    // A frame whose only drawing is `quad` in the sprites, with the blend of `blend`.
    std::vector<std::uint8_t> DrawSprite(const Tests::GuiBlendCase& blend, const OriginalQuad& quad)
    {
        Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
        Tests::SetSpriteBlend(canvas.sprites, blend);
        canvas.sprites.SetColor(Color{});
        canvas.sprites.Quad(quad);
        canvas.flushSprites();
        m_target->Present();
        return ReadPixels();
    }

    std::unique_ptr<GpuDevice> m_device;
    std::unique_ptr<GpuTextureTable> m_textures;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Platform::Sdl::SdlClock m_clock;
    Core::PixelSize m_screen{Side, Side};
    std::unique_ptr<GpuFrameTarget> m_target;
};

TEST_F(GpuGuiRendererTest, AnUntexturedTriangleFillsItsPixels)
{
    const std::vector<std::uint8_t> pixels =
        DrawList([](GuiDrawList& list) { list.Draw(Command(AddRectangle(list, 10, 10, 30, 30, PremultipliedRed))); });

    EXPECT_EQ(PixelAt(pixels, 12, 28), Red);
    EXPECT_EQ(PixelAt(pixels, 12, 12), Red);
    EXPECT_EQ(PixelAt(pixels, 40, 40), Black);
    EXPECT_EQ(PixelAt(pixels, 12, 5), Black);
}

TEST_F(GpuGuiRendererTest, TranslationMovesTheMesh)
{
    const std::vector<std::uint8_t> pixels = DrawList(
        [](GuiDrawList& list) { list.Draw(Command(AddRectangle(list, 0, 0, 10, 10, PremultipliedRed), {20, 30})); });

    EXPECT_EQ(PixelAt(pixels, 25, 35), Red);
    EXPECT_EQ(PixelAt(pixels, 5, 5), Black);
}

TEST_F(GpuGuiRendererTest, TheScissorCutsAtItsTopLeftEdge)
{
    const std::vector<std::uint8_t> pixels = DrawList(
        [](GuiDrawList& list)
        { list.Draw(Command(AddRectangle(list, 0, 0, 40, 40, PremultipliedRed), {}, GuiScissor{0, 0, 20, 20})); });

    EXPECT_EQ(PixelAt(pixels, 15, 15), Red);
    EXPECT_EQ(PixelAt(pixels, 25, 15), Black);
    EXPECT_EQ(PixelAt(pixels, 15, 25), Black);
}

TEST_F(GpuGuiRendererTest, HalfAlphaBlendsPremultiplied)
{
    const std::vector<std::uint8_t> pixels = DrawList(
        [](GuiDrawList& list)
        {
            list.Draw(Command(AddRectangle(list, 0, 0, 64, 64, Pack(255, 255, 255, 255))));
            list.Draw(Command(AddRectangle(list, 0, 0, 32, 32, Pack(0x80, 0, 0, 0x80))));
        });

    ExpectNear(PixelAt(pixels, 10, 10), Rgb{255, 127, 127});
    EXPECT_EQ(PixelAt(pixels, 50, 50), White);
}

// The texture's first row is its top: uv (0, 0) is the quad's top left corner on screen, so each quadrant shows its own
// texel times the vertex color.
TEST_F(GpuGuiRendererTest, ATexturedQuadSamplesItsTopLeftTexelAtTheTopLeft)
{
    const std::vector<std::uint8_t> pixels = DrawList(
        [](GuiDrawList& list)
        {
            GuiDrawCommand command = Command(AddRectangle(list, 8, 8, 40, 40, Pack(128, 255, 64, 255)));
            command.texture = QuadrantsSlot;
            list.Draw(command);
        });

    ExpectNear(PixelAt(pixels, 12, 12), Rgb{100, 100, 12});
    ExpectNear(PixelAt(pixels, 36, 12), Rgb{25, 200, 25});
    ExpectNear(PixelAt(pixels, 12, 36), Rgb{50, 50, 50});
    ExpectNear(PixelAt(pixels, 36, 36), Rgb{125, 250, 12});
}

// A scissor belongs to its command: the sprites drawn after it, in the same pass, are not cut.
TEST_F(GpuGuiRendererTest, TheScissorDoesNotCutTheSpritesAfterIt)
{
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.gui.Draw(Command(AddRectangle(canvas.gui, 0, 0, 8, 8, PremultipliedRed), {}, GuiScissor{0, 0, 4, 4}));
    canvas.flushGui();
    canvas.sprites.Quad(OriginalQuad{.slot = WhiteSlot, .x = 20, .y = 20, .width = 20, .height = 20});
    m_target->Present();

    const std::vector<std::uint8_t> pixels = ReadPixels();

    EXPECT_EQ(PixelAt(pixels, 2, 2), Red);
    EXPECT_EQ(PixelAt(pixels, 6, 6), Black);
    EXPECT_EQ(PixelAt(pixels, 30, 30), White);
}

// The GUI is interface: after the render scale's mark it draws at the window's size, with crisp edges, where the scene
// before the mark is drawn at half and stretched.
TEST_F(GpuGuiRendererTest, TheGuiDrawsAtTheWindowsSizeUnderTheRenderScale)
{
    MakeTarget(50);
    Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
    canvas.endScene();
    canvas.gui.Draw(Command(AddRectangle(canvas.gui, 9, 9, 31, 31, PremultipliedRed)));
    canvas.flushGui();
    m_target->Present();

    const std::vector<std::uint8_t> pixels = ReadPixels();

    EXPECT_EQ(PixelAt(pixels, 8, 20), Black);
    EXPECT_EQ(PixelAt(pixels, 9, 20), Red);
    EXPECT_EQ(PixelAt(pixels, 30, 20), Red);
    EXPECT_EQ(PixelAt(pixels, 31, 20), Black);
    EXPECT_EQ(PixelAt(pixels, 20, 8), Black);
    EXPECT_EQ(PixelAt(pixels, 20, 9), Red);
}

TEST_F(GpuGuiRendererTest, ACommandWhoseTextureIsMissingDrawsNothing)
{
    const std::vector<std::uint8_t> pixels = DrawList(
        [](GuiDrawList& list)
        {
            GuiDrawCommand command = Command(AddRectangle(list, 0, 0, 64, 64, PremultipliedRed));
            command.texture = TextureSlot{static_cast<std::uint16_t>(QuadrantsSlot.value + 1)};
            list.Draw(command);
        });

    EXPECT_EQ(PixelAt(pixels, 30, 30), Black);
}

// The same picture, pixel for pixel; else how many bytes differ and the first.
void ExpectSamePixels(const std::vector<std::uint8_t>& actual, const std::vector<std::uint8_t>& expected)
{
    ASSERT_EQ(actual.size(), expected.size());
    std::size_t differing = 0;
    std::optional<std::size_t> first;
    for (std::size_t byte = 0; byte < actual.size(); ++byte)
    {
        if (actual[byte] != expected[byte])
        {
            ++differing;
            first = first.value_or(byte);
        }
    }
    EXPECT_EQ(differing, 0u) << "the first at byte " << first.value_or(0) << ": " << int{actual[first.value_or(0)]}
                             << " contra " << int{expected[first.value_or(0)]};
}

// GlGuiRendererTest's case: each blend the ported 2D has, over gray, gives the pixels of the SpriteBatch quad with that
// blend and alpha test, the same texels in straight colors.
TEST_F(GpuGuiRendererTest, TheGuiDrawsEachBlendAsTheSpriteBatch)
{
    constexpr float Gray = 0.5f;
    m_target->SetBackground(glm::vec3{Gray});
    const std::vector<std::uint8_t> gray = DrawList([](GuiDrawList& /*list*/) {});
    for (const Tests::GuiBlendCase& blend : Tests::SpriteBlendCases)
    {
        SCOPED_TRACE(blend.name);
        const std::vector<std::uint8_t> gui = DrawList(
            [&blend](GuiDrawList& list)
            {
                // A ported blend's mesh holds the batch's y up negated: the screen's rows from -Side to 0.
                GuiDrawCommand command = Command(AddRectangle(list, 0, -Side, Side, 0, Pack(255, 255, 255, 255)));
                command.texture = AlphaColumnsSlot;
                command.blend = blend.gui;
                list.Draw(command);
            });

        const std::vector<std::uint8_t> sprite =
            DrawSprite(blend, OriginalQuad{.slot = AlphaColumnsSlot, .width = Side, .height = Side});

        ExpectSamePixels(gui, sprite);
        EXPECT_FALSE(gui == gray) << "the quad left the gray as it was";
    }
}
} // namespace
} // namespace Client::Render::Gpu
