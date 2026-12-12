#include "Render/Gl/GlGuiRenderer.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"
#include "support/GlDrawTest.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Core::PixelSize;
using Client::Render::GuiDrawCommand;
using Client::Render::GuiDrawList;
using Client::Render::GuiMeshId;
using Client::Render::GuiScissor;
using Client::Render::GuiVertex;
using Client::Render::Gl::GlGuiRenderer;
using Client::Render::Gl::Rgba8;
using Client::Render::Gl::TextureTable;
using Client::Tests::FramebufferSide;

constexpr PixelSize Screen{FramebufferSide, FramebufferSide};

// r in the lowest byte, as GuiVertex says.
constexpr std::uint32_t Pack(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
{
    return static_cast<std::uint32_t>(red) | (static_cast<std::uint32_t>(green) << 8) |
           (static_cast<std::uint32_t>(blue) << 16) | (static_cast<std::uint32_t>(alpha) << 24);
}

constexpr std::uint32_t PremultipliedRed = Pack(255, 0, 0, 255);

// Two triangles covering [left, right) × [top, bottom), in pixels from the top left.
GuiMeshId AddRectangle(GuiDrawList& list, float left, float top, float right, float bottom, std::uint32_t color)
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
    }

    std::vector<Rgba8> DrawList()
    {
        m_gui->Draw(m_list, *m_textures, Screen);
        EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
        return m_framebuffer->ReadPixels();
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
} // namespace
