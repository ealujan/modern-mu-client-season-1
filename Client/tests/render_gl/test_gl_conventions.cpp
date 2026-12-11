#include "Render/Gl/GlConventions.h"

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/GlRenderer.h"
#include "Render/Gl/GlTexture.h"
#include "Render/Gl/Shaders.h"
#include "support/GlDrawTest.h"
#include "support/GlTestContext.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Client::Platform::Sdl::GlFunctions;
using Client::Render::Gl::ClipSpaceVertexShader;
using Client::Render::Gl::GlTexture;
using Client::Render::Gl::ModelVertexShader;
using Client::Render::Gl::Rgba8;
using Client::Render::Gl::SpriteVertexShader;
using Client::Render::Gl::UsesVulkanConventions;
using Client::Render::Gl::VulkanClipSpaceDefine;
using Client::Tests::FramebufferSide;
using Client::Tests::TestQuad;
using Client::Tests::UniformColor;

// Whether GL_VERSION or GL_RENDERER names Mesa (llvmpipe included): the GL spec leaves the tie to the implementation.
bool IsMesa(const GlFunctions& gl)
{
    for (const GLenum name : {GLenum{GL_VERSION}, GLenum{GL_RENDERER}})
    {
        const auto* text = reinterpret_cast<const char*>(gl.getString(name));
        const std::string_view value = text == nullptr ? std::string_view{} : std::string_view{text};
        if (value.find("Mesa") != std::string_view::npos || value.find("llvmpipe") != std::string_view::npos)
        {
            return true;
        }
    }
    return false;
}

using GlConventionsTest = Client::Tests::GlTest;
using GlConventionsDrawTest = Client::Tests::GlDrawTest;

constexpr Rgba8 Transparent{0, 0, 0, 0};
constexpr Rgba8 White{255, 255, 255, 255};
constexpr std::string_view SkipOutsideMesa =
    "el desempate de un pixel exacto sobre un borde lo deja libre la especificación de GL: se fija solo con Mesa";
constexpr std::string_view SkipWithoutClipControl =
    "el contexto no tiene glClipControl: dibuja con las convenciones de GL (Render/Gl/GlConventions.h)";

// What the loader leaves in a context with clip control: the address only has to be there.
void GLAPIENTRY AnyClipControl(GLenum /*origin*/, GLenum /*depth*/) {}

GLint Integer(const GlFunctions& gl, GLenum name)
{
    GLint value = 0;
    gl.getIntegerv(name, &value);
    return value;
}

// The define ClipSpaceVertexShader inserts is the one both vertex shaders read.
TEST(GlConventionsShaderTest, BothVertexShadersReadTheDefine)
{
    const std::string ifdef = "#ifdef " + std::string(VulkanClipSpaceDefine) + "\n";
    EXPECT_NE(SpriteVertexShader.find(ifdef), std::string_view::npos);
    EXPECT_NE(ModelVertexShader.find(ifdef), std::string_view::npos);
}

TEST(GlConventionsShaderTest, GlsConventionsLeaveTheVertexShaderAsItIs)
{
    EXPECT_EQ(ClipSpaceVertexShader(GlFunctions{}, SpriteVertexShader), SpriteVertexShader);
}

TEST(GlConventionsShaderTest, VulkansDefineTheClipSpaceRightAfterTheVersion)
{
    GlFunctions gl;
    gl.clipControl = &AnyClipControl;
    const std::string_view version = "#version 330 core\n";
    ASSERT_TRUE(SpriteVertexShader.starts_with(version));

    const std::string source = ClipSpaceVertexShader(gl, SpriteVertexShader);

    EXPECT_EQ(source, std::string(version) + "#define MU_VULKAN_CLIP_SPACE\n" +
                          std::string(SpriteVertexShader.substr(version.size())));
}

// The renderers set the state once, when they are created.
TEST_F(GlConventionsTest, WithClipControlTheContextTakesVulkansConventions)
{
    if (!UsesVulkanConventions(Gl()))
    {
        GTEST_SKIP() << SkipWithoutClipControl;
    }

    const auto renderer = Client::Render::Gl::GlRenderer::Create(Gl());

    ASSERT_TRUE(renderer.HasValue()) << renderer.Error();
    EXPECT_EQ(Integer(Gl(), GL_CLIP_ORIGIN), GLint{GL_UPPER_LEFT});
    EXPECT_EQ(Integer(Gl(), GL_CLIP_DEPTH_MODE), GLint{GL_ZERO_TO_ONE});
    EXPECT_EQ(Integer(Gl(), GL_FRONT_FACE), GLint{GL_CW});
    EXPECT_EQ(Integer(Gl(), GL_PROVOKING_VERTEX), GLint{GL_FIRST_VERTEX_CONVENTION});
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// A context whose loader found no glClipControl, as macOS's 4.1: only the provoking vertex changes.
TEST_F(GlConventionsTest, WithoutClipControlTheContextKeepsGlsOwn)
{
    GlFunctions withoutClipControl = Gl();
    withoutClipControl.clipControl = nullptr;

    const auto renderer = Client::Render::Gl::GlModelRenderer::Create(withoutClipControl);

    ASSERT_TRUE(renderer.HasValue()) << renderer.Error();
    EXPECT_EQ(Integer(Gl(), GL_FRONT_FACE), GLint{GL_CCW});
    EXPECT_EQ(Integer(Gl(), GL_PROVOKING_VERTEX), GLint{GL_FIRST_VERTEX_CONVENTION});
    if (UsesVulkanConventions(Gl()))
    {
        EXPECT_EQ(Integer(Gl(), GL_CLIP_ORIGIN), GLint{GL_LOWER_LEFT});
        EXPECT_EQ(Integer(Gl(), GL_CLIP_DEPTH_MODE), GLint{GL_NEGATIVE_ONE_TO_ONE});
    }
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// Vulkan's top-left rule, as SDL GPU covers it: from y = 10.5 to 20.5 (y up), row 20's center lies on the top edge and
// is in, and row 10's lies on the bottom edge and is out. The picture stays upright in the offscreen framebuffer.
TEST_F(GlConventionsDrawTest, APixelCenterOnAHorizontalEdgeGoesToItsTopEdge)
{
    if (!UsesVulkanConventions(Gl()))
    {
        GTEST_SKIP() << SkipWithoutClipControl;
    }
    if (!IsMesa(Gl()))
    {
        GTEST_SKIP() << SkipOutsideMesa;
    }
    const Client::Core::Expected<GlTexture, std::string> white =
        GlTexture::Upload(Gl(),
                          Client::Data::Textures::Texture{.width = 1,
                                                          .height = 1,
                                                          .textureWidth = 1,
                                                          .textureHeight = 1,
                                                          .format = Client::Data::Textures::PixelFormat::Rgba,
                                                          .pixels = {255, 255, 255, 255}},
                          {});
    ASSERT_TRUE(white.HasValue()) << white.Error();
    constexpr float Bottom = 10.5f;
    constexpr float Top = 20.5f;

    Draw(white.Value(), TestQuad{.bottom = Bottom, .top = Top});

    const std::vector<Rgba8> pixels = m_framebuffer->ReadPixels();
    constexpr int FirstRow = 11;
    constexpr int LastRow = 20;
    EXPECT_EQ(UniformColor(pixels, FramebufferSide, 0, FirstRow, FramebufferSide, LastRow + 1), std::optional{White});
    EXPECT_EQ(UniformColor(pixels, FramebufferSide, 0, FirstRow - 1, FramebufferSide, FirstRow),
              std::optional{Transparent});
    EXPECT_EQ(UniformColor(pixels, FramebufferSide, 0, LastRow + 1, FramebufferSide, LastRow + 2),
              std::optional{Transparent});
}
} // namespace
