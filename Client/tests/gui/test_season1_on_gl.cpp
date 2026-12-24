#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/GlGuiRenderer.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "support/FakeClock.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GlTestContext.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The GUI's OpenGL renderer draws a season1 document as the game's 2D does (Season1ElementsTest checks the same
// elements' meshes without a window).
namespace Client::Gui
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr std::string_view DocumentName = "season1.rml";

Render::CanvasTransform CenterOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Center);
}

// The ported batch on `canvas`, as a quad of the original starts it.
Render::SpriteBatch BatchOn(const Render::CanvasTransform& canvas)
{
    Render::SpriteBatch batch;
    batch.Begin(canvas.screen);
    batch.SetCanvas(canvas);
    return batch;
}

// OpenGL draws a season1 document beside the game's own drawing of the same thing: the GUI's renderer and the 2D's, on
// one 1024 × 768 framebuffer cleared to gray, with the fonts of FakeGlyphRasterizer.
class Season1OnGlTest : public Tests::GlTest
{
protected:
    void SetUp() override
    {
        GlTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        auto framebuffer = Render::Gl::GlFramebuffer::Create(Gl(), Xga.width, Xga.height);
        ASSERT_TRUE(framebuffer.HasValue()) << framebuffer.Error();
        m_framebuffer.emplace(std::move(framebuffer).Value());
        auto gui = Render::Gl::GlGuiRenderer::Create(Gl());
        ASSERT_TRUE(gui.HasValue()) << gui.Error();
        m_gui.emplace(std::move(gui).Value());
        auto sprites = Render::Gl::GlSpriteRenderer::Create(Gl());
        ASSERT_TRUE(sprites.HasValue()) << sprites.Error();
        m_sprites.emplace(std::move(sprites).Value());
        m_textures.emplace(Gl());
    }

    // `body` alone in a season1 document on the center canvas, drawn by the GUI's renderer over gray.
    [[nodiscard]] std::vector<Render::Gl::Rgba8> DrawDocument(std::string_view body)
    {
        {
            std::ofstream file(m_folder.Path() / DocumentName);
            file << "<rml><head><style>body { width: 640dp; height: 480dp; } "
                    "mu-text { position: absolute; display: block; }</style></head><body>"
                 << body << "</body></rml>";
        }
        auto host = GuiHost::Create(GuiServices{.textures = *m_textures,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = FakeFonts()},
                                    Xga);
        EXPECT_TRUE(host.HasValue()) << (host.HasValue() ? "" : host.Error());
        if (!host.HasValue())
            return {};
        m_host = std::move(host).Value();
        const auto window = m_host->OpenDocument(DocumentName);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        if (!window.HasValue())
            return {};
        m_host->Update();
        m_host->Render(window.Value(), CenterOf(Xga), m_list);
        ClearToGray();
        m_gui->Draw(m_list, *m_textures, Xga);
        return m_framebuffer->ReadPixels();
    }

    // `batch` drawn by the 2D's renderer over gray.
    [[nodiscard]] std::vector<Render::Gl::Rgba8> DrawBatch(const Render::SpriteBatch& batch)
    {
        ClearToGray();
        m_sprites->Draw(batch, *m_textures, m_log);
        return m_framebuffer->ReadPixels();
    }

    void ClearToGray() const
    {
        Gl().clearColor(0.5f, 0.5f, 0.5f, 1.0f);
        Gl().clear(GL_COLOR_BUFFER_BIT);
    }

    static Render::Frame::RasterizerFactory FakeFonts()
    {
        return [](const Render::ScreenLayout& /*layout*/)
                   -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
        { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<Tests::FakeGlyphRasterizer>()); };
    }

    Tests::TemporaryFolder m_folder{"season1-on-gl"};
    FolderSkinFiles m_skins{m_folder.Path()};
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Warning};
    Tests::FakeClock m_clock;
    std::optional<Render::Gl::GlFramebuffer> m_framebuffer;
    std::optional<Render::Gl::GlGuiRenderer> m_gui;
    std::optional<Render::Gl::GlSpriteRenderer> m_sprites;
    // Before the host, which releases its slots in it, and its list, which it releases its meshes from.
    std::optional<Render::Gl::TextureTable> m_textures;
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
};

// The same pixels the game's text drawer gives (Render::Frame::TextCacheDrawer in a batch with BlendMode::Alpha): the
// half transparent background blends straight, alpha included, not multiplied by its alpha twice.
TEST_F(Season1OnGlTest, ATextWithABackgroundDrawsAsTheGame)
{
    constexpr std::uint32_t Background = 0x80204060;
    const std::vector<Render::Gl::Rgba8> drawn = DrawDocument(std::format(
        R"(<mu-text text="Hello" mode="alpha" background="{:08x}" style="left: 100dp; top: 50dp;"/>)", Background));

    const Tests::FakeGlyphRasterizer font;
    Render::Text::TextCache cache(font, *m_textures);
    Render::SpriteBatch batch = BatchOn(CenterOf(Xga));
    batch.SetBlend(Render::BlendMode::Alpha);
    Render::Frame::TextCacheDrawer drawer(cache, batch, m_log);
    drawer.Draw(100, 50, "Hello", Render::Text::TextStyle{.colors = {.background = Render::PackedColor{Background}}});
    const std::vector<Render::Gl::Rgba8> game = DrawBatch(batch);

    ASSERT_EQ(drawn.size(), game.size());
    const auto differing = std::ranges::count_if(std::views::iota(std::size_t{0}, drawn.size()),
                                                 [&](std::size_t pixel) { return !(drawn[pixel] == game[pixel]); });
    EXPECT_EQ(differing, 0);
    const auto gray = game.front();
    EXPECT_GT(std::ranges::count_if(game, [gray](Render::Gl::Rgba8 pixel) { return !(pixel == gray); }), 0);
    EXPECT_TRUE(m_sink.lines.empty()) << m_sink.lines.front();
}
} // namespace
} // namespace Client::Gui
