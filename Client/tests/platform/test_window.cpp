#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/ScreenChange.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Platform/WindowPlan.h"
#include "support/CorePrinters.h"
#include "support/GlTestContext.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_video.h>
#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>

// Opens the window with its 3.3 core context, so it needs a display: it has the gl label and is skipped without one,
// unless MU_CLIENT_REQUIRE_GL=1 (like the render_gl/ tests, support/GlTestContext.h).
namespace
{
using Client::Core::PixelSize;
using Client::Platform::DisplayMode;
using Client::Platform::Resolution;
using Client::Platform::WindowPlan;
using Client::Platform::Sdl::ChangeScreenOf;
using Client::Platform::Sdl::GlDepthBits;
using Client::Platform::Sdl::ScreenStep;
using Client::Platform::Sdl::SdlContext;
using Client::Platform::Sdl::Window;
using Client::Platform::Sdl::WindowGraphics;
using Client::Platform::Sdl::WindowOptions;

class WindowTest : public ::testing::Test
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

    // SDL goes first: the window is destroyed before SDL_Quit.
    std::unique_ptr<SdlContext> m_sdl;
    std::optional<Window> m_window;
};

WindowPlan ScreenPlan(DisplayMode mode, Resolution size)
{
    return WindowPlan{.mode = mode, .size = size, .aboveTheMaximum = std::nullopt};
}

bool IsFullscreen(const Window& window)
{
    return (SDL_GetWindowFlags(window.Handle()) & SDL_WINDOW_FULLSCREEN) != 0;
}

// The depth bits of the window's context, as the driver gave them.
int DepthBits()
{
    int bits = 0;
    EXPECT_TRUE(SDL_GL_GetAttribute(SDL_GL_DEPTH_SIZE, &bits)) << SDL_GetError();
    return bits;
}

// SDL does not send SDL_EVENT_TEXT_INPUT until SDL_StartTextInput (SDL_keyboard.h).
TEST_F(WindowTest, StartsAndStopsTheTextInput)
{
    ASSERT_TRUE(m_window->StartTextInput().HasValue());
    EXPECT_TRUE(m_window->TextInputActive());

    ASSERT_TRUE(m_window->StopTextInput().HasValue());
    EXPECT_FALSE(m_window->TextInputActive());
}

// Without SDL_WINDOW_HIGH_PIXEL_DENSITY, on Xvfb, 1.
TEST_F(WindowTest, HasAPositivePixelDensity)
{
    EXPECT_GT(m_window->PixelDensity(), 0.0f);
}

// Asked for GlDepthBits, the driver gives at least that many: the precision of SDL GPU's frame, which the parity tests
// need.
TEST_F(WindowTest, HasTheDepthBitsItAsksFor)
{
    EXPECT_GE(DepthBits(), GlDepthBits);
}

#ifdef __linux__
// The same window through EGL, SDL's path on Wayland. The hint goes before SDL starts and is dropped after it stops.
// Linux only: on Windows SDL would look for EGL in ANGLE's libEGL.dll, which the client does not ship, and the window
// never goes through EGL there.
class EglWindowTest : public WindowTest
{
protected:
    void SetUp() override
    {
        SDL_SetHint(SDL_HINT_VIDEO_FORCE_EGL, "1");
        WindowTest::SetUp();
    }

    void TearDown() override
    {
        m_window.reset();
        m_sdl.reset();
        SDL_ResetHint(SDL_HINT_VIDEO_FORCE_EGL);
    }
};

// EGL gives exactly the bits asked for: with the original's 16, OpenGL drew nearly coplanar surfaces unlike SDL GPU's
// 24-bit frame on Wayland (render_parity/test_frame_parity.cpp, NearlyCoplanarSquares).
TEST_F(EglWindowTest, HasTheDepthBitsItAsksFor)
{
    EXPECT_GE(DepthBits(), GlDepthBits);
}
#endif

// A GPU device claims this window, so it has no GL of its own.
TEST_F(WindowTest, OpensWithoutOpenGl)
{
    Client::Core::Expected<Window, std::string> window =
        Window::Create(*m_sdl, WindowOptions{.graphics = WindowGraphics::None});
    ASSERT_TRUE(window.HasValue()) << window.Error();

    EXPECT_EQ(window.Value().Gl(), nullptr);
    EXPECT_NE(window.Value().Handle(), nullptr);
    EXPECT_EQ(window.Value().PixelSize().width, WindowOptions{}.width);
    EXPECT_EQ(window.Value().PixelSize().height, WindowOptions{}.height);
    EXPECT_EQ(window.Value().VSync(), WindowOptions{}.vsync);
    EXPECT_TRUE(window.Value().VSyncError().empty());
    window.Value().Swap();
}

// The options panel's VSync while the game runs: the context's swap interval is asked again. Every driver the tests
// meet takes 0, which Xvfb's refused at the start's On.
TEST_F(WindowTest, VSyncOffWhileRunningIsWhatTheContextTook)
{
    m_window->SetVSync(Client::Platform::VSyncMode::Off);

    EXPECT_EQ(m_window->VSync(), Client::Platform::VSyncMode::Off);
    EXPECT_EQ(m_window->VSyncError(), "");
}

// A mode the context refuses (On on Xvfb) is reported as the interval the context kept, with SDL's reason.
TEST_F(WindowTest, VSyncWhileRunningReportsTheContextsInterval)
{
    m_window->SetVSync(Client::Platform::VSyncMode::On);

    int interval = 0;
    ASSERT_TRUE(SDL_GL_GetSwapInterval(&interval)) << SDL_GetError();
    EXPECT_EQ(Client::Platform::Sdl::SwapIntervalFor(m_window->VSync()), interval);
    EXPECT_EQ(m_window->VSyncError().empty(), m_window->VSync() == Client::Platform::VSyncMode::On);
}

// A GPU device presents the window: the mode is kept for it as asked.
TEST_F(WindowTest, WithoutOpenGlVSyncWhileRunningIsRemembered)
{
    Client::Core::Expected<Window, std::string> window = Window::Create(
        *m_sdl, WindowOptions{.vsync = Client::Platform::VSyncMode::Off, .graphics = WindowGraphics::None});
    ASSERT_TRUE(window.HasValue()) << window.Error();

    window.Value().SetVSync(Client::Platform::VSyncMode::On);

    EXPECT_EQ(window.Value().VSync(), Client::Platform::VSyncMode::On);
    EXPECT_EQ(window.Value().VSyncError(), "");
}

// The options panel's resolution while the game runs.
TEST_F(WindowTest, ChangesToAnotherWindowedSize)
{
    Client::Core::Expected<Window, std::string> window =
        Window::Create(*m_sdl, WindowOptions{.width = 1920, .height = 1080, .graphics = WindowGraphics::None});
    ASSERT_TRUE(window.HasValue()) << window.Error();

    const Client::Core::Expected<void, std::string> changed =
        window.Value().ChangeScreen(ScreenPlan(DisplayMode::Windowed, {1600, 900}));

    ASSERT_TRUE(changed.HasValue()) << changed.Error();
    EXPECT_EQ(window.Value().PixelSize(), (PixelSize{1600, 900}));
}

// The new size stays in the middle of the display, as the window opened.
TEST_F(WindowTest, AWindowedSizeIsCenteredOnItsDisplay)
{
    constexpr Resolution Size{800, 600};

    ASSERT_TRUE(m_window->ChangeScreen(ScreenPlan(DisplayMode::Windowed, Size)).HasValue());

    SDL_Rect display{};
    ASSERT_TRUE(SDL_GetDisplayBounds(SDL_GetDisplayForWindow(m_window->Handle()), &display)) << SDL_GetError();
    int x = 0;
    int y = 0;
    ASSERT_TRUE(SDL_GetWindowPosition(m_window->Handle(), &x, &y)) << SDL_GetError();
    EXPECT_EQ(x, display.x + (display.w - Size.width) / 2);
    EXPECT_EQ(y, display.y + (display.h - Size.height) / 2);
}

// Leaving borderless for windowed takes the size asked, not the one the window had before borderless.
TEST_F(WindowTest, BorderlessThenWindowedTakesTheAskedSize)
{
    ASSERT_TRUE(m_window->ChangeScreen(ScreenPlan(DisplayMode::Borderless, {800, 600})).HasValue());

    const Client::Core::Expected<void, std::string> changed =
        m_window->ChangeScreen(ScreenPlan(DisplayMode::Windowed, {1600, 900}));

    ASSERT_TRUE(changed.HasValue()) << changed.Error();
    EXPECT_FALSE(IsFullscreen(*m_window));
    EXPECT_EQ(m_window->PixelSize(), (PixelSize{1600, 900}));
}

// No display has a mode that large: the window stays as it was, at its size and windowed.
TEST_F(WindowTest, AFullscreenSizeTheDisplayLacksLeavesTheWindow)
{
    const PixelSize before = m_window->PixelSize();

    const Client::Core::Expected<void, std::string> changed =
        m_window->ChangeScreen(ScreenPlan(DisplayMode::Fullscreen, {16384, 16384}));

    EXPECT_FALSE(changed.HasValue());
    EXPECT_FALSE(IsFullscreen(*m_window));
    EXPECT_EQ(m_window->PixelSize(), before);
}

// A step the window manager refuses after others went through: the window gets back its size and position, not the
// half-applied ones.
TEST_F(WindowTest, AStepThatFailsLeavesTheSizeAndPositionItHad)
{
    SDL_Window* const handle = m_window->Handle();
    const PixelSize before = m_window->PixelSize();
    int x = 0;
    int y = 0;
    ASSERT_TRUE(SDL_GetWindowPosition(handle, &x, &y)) << SDL_GetError();

    const auto changed = ChangeScreenOf(handle, ScreenPlan(DisplayMode::Windowed, {1600, 900}),
                                        [](ScreenStep step) { return step == ScreenStep::Move; });

    EXPECT_FALSE(changed.HasValue());
    // The resize and the move are requests: wait for the ones the window manager still holds.
    SDL_SyncWindow(handle);
    EXPECT_EQ(m_window->PixelSize(), before);
    int afterX = 0;
    int afterY = 0;
    ASSERT_TRUE(SDL_GetWindowPosition(handle, &afterX, &afterY)) << SDL_GetError();
    EXPECT_EQ(afterX, x);
    EXPECT_EQ(afterY, y);
}

// The mode was set and entering fullscreen failed: the window keeps the fullscreen mode it had, not the new one.
TEST_F(WindowTest, AFailedFullscreenKeepsTheFullscreenModeItHad)
{
    SDL_Window* const handle = m_window->Handle();
    ASSERT_EQ(SDL_GetWindowFullscreenMode(handle), nullptr);

    const auto changed = ChangeScreenOf(handle, ScreenPlan(DisplayMode::Fullscreen, {800, 600}),
                                        [](ScreenStep step) { return step == ScreenStep::EnterFullscreen; });

    EXPECT_FALSE(changed.HasValue());
    EXPECT_FALSE(IsFullscreen(*m_window));
    EXPECT_EQ(SDL_GetWindowFullscreenMode(handle), nullptr);
}

// Borderless covered the display and leaving it failed at the size: the window is borderless again.
TEST_F(WindowTest, AFailedWindowedChangeFromBorderlessGoesBackToBorderless)
{
    SDL_Window* const handle = m_window->Handle();
    ASSERT_TRUE(m_window->ChangeScreen(ScreenPlan(DisplayMode::Borderless, {800, 600})).HasValue());
    const bool fullscreen = IsFullscreen(*m_window);

    const auto changed = ChangeScreenOf(handle, ScreenPlan(DisplayMode::Windowed, {1600, 900}),
                                        [](ScreenStep step) { return step == ScreenStep::Resize; });

    EXPECT_FALSE(changed.HasValue());
    EXPECT_EQ(IsFullscreen(*m_window), fullscreen);
    EXPECT_EQ(SDL_GetWindowFullscreenMode(handle), nullptr);
}

// The error is the step's own, not whatever the restore calls left in SDL.
TEST_F(WindowTest, AFailedStepKeepsItsErrorAfterTheRestore)
{
    const auto changed = ChangeScreenOf(m_window->Handle(), ScreenPlan(DisplayMode::Windowed, {1600, 900}),
                                        [](ScreenStep step) { return step == ScreenStep::Move; });

    ASSERT_FALSE(changed.HasValue());
    EXPECT_NE(changed.Error().find("step refused"), std::string::npos) << changed.Error();
}
} // namespace
