#include "Render/Gl/GlGuiRenderer.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "support/GlDrawTest.h"
#include "support/GuiBlendCases.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Core::PixelSize;
using Client::Data::Textures::LoadedTexture;
using Client::Data::Textures::PixelFormat;
using Client::Data::Textures::Texture;
using Client::Render::GuiDrawCommand;
using Client::Render::GuiDrawList;
using Client::Render::GuiMeshId;
using Client::Render::GuiScissor;
using Client::Render::GuiVertex;
using Client::Render::OriginalQuad;
using Client::Render::SpriteBatch;
using Client::Render::TextureSlot;
using Client::Render::Gl::GlGuiRenderer;
using Client::Render::Gl::GlSpriteRenderer;
using Client::Render::Gl::Rgba8;
using Client::Render::Gl::TextureTable;
using Client::Tests::FramebufferSide;

constexpr PixelSize Screen{FramebufferSide, FramebufferSide};

// A vertex color from its bytes, over 255 as the GUI read them before its colors were floats.
constexpr glm::vec4 Pack(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
{
    constexpr float MaxByte = 255.0f;
    return {static_cast<float>(red) / MaxByte, static_cast<float>(green) / MaxByte, static_cast<float>(blue) / MaxByte,
            static_cast<float>(alpha) / MaxByte};
}

constexpr glm::vec4 PremultipliedRed = Pack(255, 0, 0, 255);

// Two triangles covering [left, right) × [top, bottom), in pixels from the top left.
GuiMeshId AddRectangle(GuiDrawList& list, float left, float top, float right, float bottom, glm::vec4 color)
{
    return list.AddMesh({{{left, top}, color, {0, 0}},
                         {{right, top}, color, {1, 0}},
                         {{right, bottom}, color, {1, 1}},
                         {{left, bottom}, color, {0, 1}}},
                        {0, 1, 2, 0, 2, 3});
}

constexpr TextureSlot QuadrantsSlot = Client::Render::FirstGuiImageTextureSlot;
constexpr TextureSlot AlphaColumnsSlot{static_cast<std::uint16_t>(QuadrantsSlot.value + 1)};
constexpr auto Side = static_cast<float>(FramebufferSide);

// A 2 × 2 texture with four distinct opaque texels, row 0 (the top) first: top left, top right, bottom left, bottom
// right.
LoadedTexture Quadrants()
{
    return {QuadrantsSlot.value,
            {},
            Texture{.width = 2,
                    .height = 2,
                    .textureWidth = 2,
                    .textureHeight = 2,
                    .format = PixelFormat::Rgba,
                    .pixels = {200, 100, 50, 255, 50, 200, 100, 255, 100, 50, 200, 255, 250, 250, 50, 255}}};
}

GuiDrawCommand Command(GuiMeshId mesh, glm::vec2 translation = {}, std::optional<GuiScissor> scissor = std::nullopt)
{
    GuiDrawCommand command;
    command.mesh = mesh;
    command.translation = translation;
    command.scissor = scissor;
    return command;
}

// What the pixel (x, y), counted from the top left, holds.
Rgba8 PixelAt(const std::vector<Rgba8>& pixels, int x, int y)
{
    return pixels[Client::Tests::PixelIndex(x, FramebufferSide - 1 - y, FramebufferSide)];
}

void ExpectNear(Rgba8 actual, Rgba8 expected)
{
    const auto withinOne = [](std::uint8_t a, std::uint8_t b) { return std::abs(a - b) <= 1; };
    EXPECT_TRUE(withinOne(actual.red, expected.red) && withinOne(actual.green, expected.green) &&
                withinOne(actual.blue, expected.blue) && withinOne(actual.alpha, expected.alpha))
        << ::testing::PrintToString(actual) << " contra " << ::testing::PrintToString(expected);
}

// The same picture, pixel for pixel; else how many pixels differ and the first.
void ExpectSamePixels(const std::vector<Rgba8>& actual, const std::vector<Rgba8>& expected)
{
    ASSERT_EQ(actual.size(), expected.size());
    std::size_t differing = 0;
    std::optional<std::size_t> first;
    for (std::size_t pixel = 0; pixel < actual.size(); ++pixel)
    {
        if (!(actual[pixel] == expected[pixel]))
        {
            ++differing;
            first = first.value_or(pixel);
        }
    }
    EXPECT_EQ(differing, 0u) << "the first at " << first.value_or(0) << ": "
                             << ::testing::PrintToString(actual[first.value_or(0)]) << " contra "
                             << ::testing::PrintToString(expected[first.value_or(0)]);
}

class GlGuiRendererTest : public Client::Tests::GlDrawTest
{
protected:
    void SetUp() override
    {
        GlDrawTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        Client::Core::Expected<GlGuiRenderer, std::string> renderer = GlGuiRenderer::Create(Gl());
        ASSERT_TRUE(renderer.HasValue()) << renderer.Error();
        m_gui.emplace(std::move(renderer).Value());
        m_textures.emplace(Gl());
        const std::array textures{Quadrants()};
        const Client::Core::Expected<void, std::string> loaded = m_textures->Load(textures);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    }

    std::vector<Rgba8> DrawList()
    {
        m_gui->Draw(m_list, *m_textures, Screen);
        EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
        return m_framebuffer->ReadPixels();
    }

    void ClearToGray()
    {
        Gl().clearColor(0.5f, 0.5f, 0.5f, 1.0f);
        Gl().clear(GL_COLOR_BUFFER_BIT);
    }

    std::optional<GlGuiRenderer> m_gui;
    std::optional<TextureTable> m_textures;
    GuiDrawList m_list;
};

TEST_F(GlGuiRendererTest, AnUntexturedTriangleFillsItsPixels)
{
    const GuiMeshId mesh = AddRectangle(m_list, 10, 10, 30, 30, PremultipliedRed);
    m_list.Draw(Command(mesh));

    const std::vector<Rgba8> pixels = DrawList();

    EXPECT_EQ(PixelAt(pixels, 12, 28), (Rgba8{255, 0, 0, 255}));
    EXPECT_EQ(PixelAt(pixels, 12, 12), (Rgba8{255, 0, 0, 255}));
    EXPECT_EQ(PixelAt(pixels, 40, 40), (Rgba8{0, 0, 0, 0}));
    EXPECT_EQ(PixelAt(pixels, 12, 5), (Rgba8{0, 0, 0, 0}));
}

TEST_F(GlGuiRendererTest, TranslationMovesTheMesh)
{
    const GuiMeshId mesh = AddRectangle(m_list, 0, 0, 10, 10, PremultipliedRed);
    m_list.Draw(Command(mesh, {20, 30}));

    const std::vector<Rgba8> pixels = DrawList();

    EXPECT_EQ(PixelAt(pixels, 25, 35), (Rgba8{255, 0, 0, 255}));
    EXPECT_EQ(PixelAt(pixels, 5, 5), (Rgba8{0, 0, 0, 0}));
}

TEST_F(GlGuiRendererTest, TheScissorCutsAtItsTopLeftEdge)
{
    const GuiMeshId mesh = AddRectangle(m_list, 0, 0, 40, 40, PremultipliedRed);
    m_list.Draw(Command(mesh, {}, GuiScissor{0, 0, 20, 20}));

    const std::vector<Rgba8> pixels = DrawList();

    EXPECT_EQ(PixelAt(pixels, 15, 15), (Rgba8{255, 0, 0, 255}));
    EXPECT_EQ(PixelAt(pixels, 25, 15), (Rgba8{0, 0, 0, 0}));
    EXPECT_EQ(PixelAt(pixels, 15, 25), (Rgba8{0, 0, 0, 0}));
}

TEST_F(GlGuiRendererTest, HalfAlphaBlendsPremultiplied)
{
    const GuiMeshId white = AddRectangle(m_list, 0, 0, 64, 64, Pack(255, 255, 255, 255));
    const GuiMeshId half = AddRectangle(m_list, 0, 0, 32, 32, Pack(0x80, 0, 0, 0x80));
    m_list.Draw(Command(white));
    m_list.Draw(Command(half));

    const std::vector<Rgba8> pixels = DrawList();

    ExpectNear(PixelAt(pixels, 10, 10), Rgba8{255, 127, 127, 255});
    EXPECT_EQ(PixelAt(pixels, 50, 50), (Rgba8{255, 255, 255, 255}));
}

// The texture's first row is its top: uv (0, 0) is the quad's top left corner on screen, so each quadrant shows its own
// texel times the vertex color.
TEST_F(GlGuiRendererTest, ATexturedQuadSamplesItsTopLeftTexelAtTheTopLeft)
{
    const GuiMeshId mesh = AddRectangle(m_list, 8, 8, 40, 40, Pack(128, 255, 64, 255));
    GuiDrawCommand command = Command(mesh);
    command.texture = QuadrantsSlot;
    m_list.Draw(command);

    const std::vector<Rgba8> pixels = DrawList();

    ExpectNear(PixelAt(pixels, 12, 12), Rgba8{100, 100, 12, 255});
    ExpectNear(PixelAt(pixels, 36, 12), Rgba8{25, 200, 25, 255});
    ExpectNear(PixelAt(pixels, 12, 36), Rgba8{50, 50, 50, 255});
    ExpectNear(PixelAt(pixels, 36, 36), Rgba8{125, 250, 12, 255});
}

// Each blend the ported 2D has, over gray: the GUI's quad gives the pixels GlSpriteRenderer gives the SpriteBatch quad
// with that blend and alpha test, the same texels in straight colors, alpha included.
TEST_F(GlGuiRendererTest, TheGuiDrawsEachBlendAsTheSpriteBatch)
{
    const std::array textures{Client::Tests::AlphaColumns(AlphaColumnsSlot)};
    ASSERT_TRUE(m_textures->Load(textures).HasValue());
    Client::Core::Expected<GlSpriteRenderer, std::string> sprites = GlSpriteRenderer::Create(Gl());
    ASSERT_TRUE(sprites.HasValue()) << sprites.Error();
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    ClearToGray();
    const std::vector<Rgba8> gray = m_framebuffer->ReadPixels();
    // A ported blend's mesh holds the batch's y up negated: the screen's rows from -Side to 0.
    const GuiMeshId mesh = AddRectangle(m_list, 0, -Side, Side, 0, Pack(255, 255, 255, 255));
    for (const Client::Tests::GuiBlendCase& blend : Client::Tests::SpriteBlendCases)
    {
        SCOPED_TRACE(blend.name);
        ClearToGray();
        GuiDrawCommand command = Command(mesh);
        command.texture = AlphaColumnsSlot;
        command.blend = blend.gui;
        m_list.ClearCommands();
        m_list.Draw(command);
        const std::vector<Rgba8> gui = DrawList();

        ClearToGray();
        SpriteBatch batch;
        batch.Begin(Screen);
        Client::Tests::SetSpriteBlend(batch, blend);
        batch.Quad(OriginalQuad{.slot = AlphaColumnsSlot, .width = Side, .height = Side});
        sprites.Value().Draw(batch, *m_textures, log);
        ASSERT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));

        ExpectSamePixels(gui, m_framebuffer->ReadPixels());
        EXPECT_FALSE(gui == gray) << "the quad left the gray as it was";
    }
}
} // namespace
