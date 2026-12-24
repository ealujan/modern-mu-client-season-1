#include "Render/Gl/GlBackend.h"

#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/FakeClock.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GlTestContext.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Opens the window with its 3.3 core context, so it needs a display: it has the gl label and is skipped without one,
// unless MU_CLIENT_REQUIRE_GL=1 (like the render_gl/ tests, support/GlTestContext.h).
namespace
{
using Client::Core::PixelSize;
using Client::Platform::Sdl::SdlContext;
using Client::Platform::Sdl::Window;
using Client::Platform::Sdl::WindowGraphics;
using Client::Platform::Sdl::WindowOptions;
using Client::Render::Gl::GlBackend;
using Client::Render::Text::IGlyphRasterizer;

Client::Core::Expected<std::unique_ptr<IGlyphRasterizer>, std::string> FakeFonts(const Client::Render::ScreenLayout&)
{
    return std::unique_ptr<IGlyphRasterizer>(std::make_unique<Client::Tests::FakeGlyphRasterizer>(1, 1));
}

class GlBackendTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Client::Core::Expected<std::unique_ptr<SdlContext>, std::string> sdl = SdlContext::Create();
        std::string error = sdl.HasValue() ? std::string() : sdl.Error();
        if (sdl.HasValue())
        {
            m_sdl = std::move(sdl).Value();
            Client::Core::Expected<Window, std::string> window = Window::Create(*m_sdl, WindowOptions{});
            if (window.HasValue())
            {
                m_window.emplace(std::move(window).Value());
                return;
            }
            error = window.Error();
        }
        if (Client::Tests::IsGlRequired(Client::Core::ReadEnvironmentVariable(Client::Tests::RequireGlVariable)))
        {
            FAIL() << Client::Tests::RequireGlVariable << "=1 y no se pudo abrir la ventana: " << error;
        }
        GTEST_SKIP() << "sin ventana (" << error << "): test salteado; con " << Client::Tests::RequireGlVariable
                     << "=1 falla";
    }

    std::unique_ptr<GlBackend> OpenBackend()
    {
        auto backend = GlBackend::Create(*m_window, m_clock, m_log);
        EXPECT_TRUE(backend.HasValue());
        return backend.HasValue() ? std::move(backend).Value() : nullptr;
    }

    // SDL goes first: the window is destroyed before SDL_Quit.
    std::unique_ptr<SdlContext> m_sdl;
    std::optional<Window> m_window;
    Client::Tests::FakeClock m_clock;
    Client::Tests::RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, Client::Core::LogLevel::Info};
};

TEST_F(GlBackendTest, DescribesTheContext)
{
    const auto backend = OpenBackend();
    ASSERT_NE(backend, nullptr);

    const std::vector<std::string> lines = backend->Describe();

    ASSERT_EQ(lines.size(), 2U);
    EXPECT_EQ(lines[0].rfind("GL_VERSION:  ", 0), 0U);
    EXPECT_EQ(lines[1].rfind("GL_RENDERER: ", 0), 0U);
}

TEST_F(GlBackendTest, FollowsThePixelSize)
{
    const auto backend = OpenBackend();
    ASSERT_NE(backend, nullptr);

    backend->Resize(PixelSize{320, 200});

    std::array<GLint, 4> viewport{};
    m_window->Gl()->getIntegerv(GL_VIEWPORT, viewport.data());
    EXPECT_EQ(viewport, (std::array<GLint, 4>{0, 0, 320, 200}));
}

TEST_F(GlBackendTest, RefusesAWindowWithoutOpenGl)
{
    const WindowOptions options{.graphics = WindowGraphics::None};
    Client::Core::Expected<Window, std::string> bare = Window::Create(*m_sdl, options);
    ASSERT_TRUE(bare.HasValue());

    const auto backend = GlBackend::Create(bare.Value(), m_clock, m_log);

    EXPECT_FALSE(backend.HasValue());
}

TEST_F(GlBackendTest, ReadsTheWindowsVSyncNote)
{
    const auto backend = OpenBackend();
    ASSERT_NE(backend, nullptr);

    EXPECT_EQ(backend->VSync(), m_window->VSync());
    EXPECT_EQ(backend->VSyncNote(), m_window->VSyncError());
}

// The options panel's VSync reaches the window's context (Window::SetVSync), and the backend reads what it took.
TEST_F(GlBackendTest, VSyncWhileRunningReachesTheWindow)
{
    const auto backend = OpenBackend();
    ASSERT_NE(backend, nullptr);

    backend->SetVSync(Client::Platform::VSyncMode::Off);

    EXPECT_EQ(m_window->VSync(), Client::Platform::VSyncMode::Off);
    EXPECT_EQ(backend->VSyncNote(), "");
}

TEST_F(GlBackendTest, OpensTheFramesOnce)
{
    const auto backend = OpenBackend();
    ASSERT_NE(backend, nullptr);

    const auto first = backend->OpenFrames(FakeFonts);
    const auto second = backend->OpenFrames(FakeFonts);

    ASSERT_TRUE(first.HasValue());
    ASSERT_TRUE(second.HasValue());
    EXPECT_EQ(&first.Value().frame, &second.Value().frame);
}
} // namespace
