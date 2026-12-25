#pragma once

#include "Platform/DisplayMode.h"
#include "Platform/VSyncMode.h"
#include "Platform/WindowPlan.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/SwapInterval.h"
#include "PlatformApi.h"

#include <SDL3/SDL_video.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

// The context is a resource that lives inside the window: created after it and destroyed before it.
namespace Client::Platform::Sdl
{
// None: the window has no graphics of its own (no SDL_WINDOW_OPENGL, no context, no GL functions); a GPU device claims
// it through Handle().
enum class WindowGraphics : std::uint8_t
{
    OpenGl,
    None,
};

// The player does not resize the window, like the original's; the options change it with ChangeScreen. Its size is a
// valid resolution (Platform/WindowPlan.h), which Main checks before creating it.
struct WindowOptions
{
    // The original's reference resolution (D-C11).
    int width = 640;
    int height = 480;
    std::string title = "MuRet";
    VSyncMode vsync = VSyncMode::On;
    // Borderless takes the desktop's mode and Fullscreen the display's closest to width × height; the frame reads the
    // size the window got (PixelSize).
    DisplayMode mode = DisplayMode::Windowed;
    WindowGraphics graphics = WindowGraphics::OpenGl;
    // Off the screen, for tests that read what the window draws: a window the size of the monitor would be
    // fullscreen to some OpenGL drivers.
    bool hidden = false;
};

struct PLATFORM_API WindowDeleter
{
    void operator()(SDL_Window* window) const;
};

struct PLATFORM_API GlContextDeleter
{
    void operator()(SDL_GLContextState* context) const;
};

class PLATFORM_API Window
{
public:
    // Needs a live SdlContext. With OpenGl creates the window and the 3.3 core context, loads GL and requests VSync.
    [[nodiscard]] static Core::Expected<Window, std::string> Create(const SdlContext& sdl,
                                                                    const WindowOptions& options);

    // Movable (Expected returns it by value) but not assignable: memberwise assignment would destroy the old window
    // before its context.
    Window(Window&&) noexcept = default;
    Window& operator=(Window&&) = delete;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ~Window() = default;

    // Native modal; returns once the notice is confirmed. The error keeps SDL_GetError().
    [[nodiscard]] Core::Expected<void, std::string> ShowErrorMessage(const std::string& message);
    // Does nothing without OpenGL.
    void Swap();
    [[nodiscard]] Core::PixelSize PixelSize() const;
    // The options' screen while the game runs, by Create's rules: Windowed leaves fullscreen and takes the plan's size,
    // centered on its display; Borderless covers the desktop; Fullscreen takes the display's closest mode. It waits for
    // the window manager, so the next frame reads the size the window got. On an error the window gets back the
    // fullscreen state, mode, size and position it had.
    [[nodiscard]] Core::Expected<void, std::string> ChangeScreen(const WindowPlan& plan);
    // So PumpEvents drops other windows' events.
    [[nodiscard]] SDL_WindowID Id() const;
    // The refresh interval of the display the window is on (SDL_GetCurrentDisplayMode), rounded to the nanosecond.
    // Empty if SDL does not know it.
    [[nodiscard]] std::optional<Core::Duration> RefreshInterval() const;
    // What stuck after ApplySwapInterval; without OpenGL, the mode asked for.
    [[nodiscard]] VSyncMode VSync() const;
    // Why the request did not stick (the SDL_GetError()); empty if it did.
    [[nodiscard]] const std::string& VSyncError() const;
    // Requests the mode again on the context, as Create does; without OpenGL only remembers it.
    void SetVSync(VSyncMode vsync);
    // Null without OpenGL.
    [[nodiscard]] const GlFunctions* Gl() const;
    // For the GPU device that claims the window.
    [[nodiscard]] SDL_Window* Handle() const;
    // Framebuffer pixels per window coordinate (SDL_GetWindowPixelDensity), for InputEventFor's mouse; 0 if SDL fails.
    [[nodiscard]] float PixelDensity() const;
    // SDL does not send SDL_EVENT_TEXT_INPUT unless asked. On some platforms starting it shows an on-screen keyboard or
    // the IME. The error carries SDL_GetError().
    [[nodiscard]] Core::Expected<void, std::string> StartTextInput();
    [[nodiscard]] Core::Expected<void, std::string> StopTextInput();
    [[nodiscard]] bool TextInputActive() const;
    // The game draws its own (UI/GameCursor.h), like the original's ShowCursor(FALSE) (0x4ba238 and 0x4b3327). The
    // error carries SDL_GetError().
    [[nodiscard]] Core::Expected<void, std::string> HideSystemCursor();

private:
    using WindowPtr = std::unique_ptr<SDL_Window, WindowDeleter>;
    using GlContextPtr = std::unique_ptr<SDL_GLContextState, GlContextDeleter>;

    Window(WindowPtr window, GlContextPtr context, std::optional<GlFunctions> gl, SwapIntervalResult vsync);

    // The context is declared after the window: members are destroyed in reverse, so the context is freed before the
    // window it lives in.
    WindowPtr m_window;
    GlContextPtr m_context;
    std::optional<GlFunctions> m_gl;
    SwapIntervalResult m_vsync;
};
} // namespace Client::Platform::Sdl
