#include "Platform/Sdl/ScreenChange.h"

#include "Core/Expected.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/WindowPlan.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <optional>
#include <string>
#include <utility>

namespace Client::Platform::Sdl
{
namespace
{
// The display's own refresh rate, for SDL_GetClosestFullscreenDisplayMode.
constexpr float DesktopRefreshRate = 0.0f;

// What ChangeScreen restores when a step fails.
struct ScreenState
{
    bool fullscreen = false;
    // Empty: borderless fullscreen at the desktop's mode.
    std::optional<SDL_DisplayMode> mode;
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
};

ScreenState CaptureScreen(SDL_Window* window)
{
    ScreenState state;
    state.fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (const SDL_DisplayMode* mode = SDL_GetWindowFullscreenMode(window))
    {
        state.mode = *mode;
    }
    SDL_GetWindowSize(window, &state.width, &state.height);
    SDL_GetWindowPosition(window, &state.x, &state.y);
    return state;
}

// So the frame reads the size the window got. False only when the window manager takes too long: the frame still reads
// the size each time.
void WaitForTheWindowManager(SDL_Window* window)
{
    static_cast<void>(SDL_SyncWindow(window));
}

// Best effort: the window is already in a state that failed, and the caller reports that failure, not this one.
void RestoreScreen(SDL_Window* window, const ScreenState& state)
{
    static_cast<void>(SDL_SetWindowFullscreenMode(window, state.mode ? &*state.mode : nullptr));
    static_cast<void>(SDL_SetWindowFullscreen(window, state.fullscreen));
    WaitForTheWindowManager(window);
    if (!state.fullscreen)
    {
        static_cast<void>(SDL_SetWindowSize(window, state.width, state.height));
        static_cast<void>(SDL_SetWindowPosition(window, state.x, state.y));
        WaitForTheWindowManager(window);
    }
}

// Runs one SDL call unless the test refuses its step; the refusal leaves an SDL error like a real failure.
template <typename Call> bool Attempt(ScreenStep step, const RefuseStep& refuse, Call call)
{
    if (refuse && refuse(step))
    {
        return SDL_SetError("step refused");
    }
    return call();
}

// The mode Fullscreen switches the display to: the closest it has to the size asked, as MuMain's.
Core::Expected<SDL_DisplayMode, std::string> ClosestMode(SDL_Window* window, Resolution size)
{
    SDL_DisplayMode mode{};
    if (!SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(window), size.width, size.height,
                                             DesktopRefreshRate, false, &mode))
    {
        return Core::Unexpected(std::string("the display has no mode for fullscreen: ") + SDL_GetError());
    }
    return mode;
}

// Borderless: over the desktop at its mode (a null mode). Fullscreen: the display's closest mode to the size.
bool CoverTheDisplay(SDL_Window* window, const WindowPlan& plan, const RefuseStep& refuse)
{
    std::optional<SDL_DisplayMode> exclusive;
    if (plan.mode == DisplayMode::Fullscreen)
    {
        auto closest = ClosestMode(window, plan.size);
        if (!closest.HasValue())
        {
            return SDL_SetError("%s", closest.Error().c_str());
        }
        exclusive = closest.Value();
    }
    return Attempt(ScreenStep::SetFullscreenMode, refuse,
                   [&] { return SDL_SetWindowFullscreenMode(window, exclusive ? &*exclusive : nullptr); }) &&
           Attempt(ScreenStep::EnterFullscreen, refuse, [&] { return SDL_SetWindowFullscreen(window, true); });
}

// Out of fullscreen, at the size, centered on the display it is on.
bool FrameTheWindow(SDL_Window* window, Resolution size, const RefuseStep& refuse)
{
    const int centered = static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(SDL_GetDisplayForWindow(window)));
    if (!Attempt(ScreenStep::LeaveFullscreen, refuse, [&] { return SDL_SetWindowFullscreen(window, false); }))
    {
        return false;
    }
    WaitForTheWindowManager(window);
    return Attempt(ScreenStep::Resize, refuse, [&] { return SDL_SetWindowSize(window, size.width, size.height); }) &&
           Attempt(ScreenStep::Move, refuse, [&] { return SDL_SetWindowPosition(window, centered, centered); });
}
} // namespace

Core::Expected<void, std::string> ChangeScreenOf(SDL_Window* window, const WindowPlan& plan, const RefuseStep& refuse)
{
    const ScreenState before = CaptureScreen(window);
    const bool windowed = plan.mode == DisplayMode::Windowed;
    if (windowed ? FrameTheWindow(window, plan.size, refuse) : CoverTheDisplay(window, plan, refuse))
    {
        WaitForTheWindowManager(window);
        return {};
    }
    // The restore calls overwrite SDL's error.
    std::string error =
        std::string("the window could not go ") + std::string(DisplayModeName(plan.mode)) + ": " + SDL_GetError();
    RestoreScreen(window, before);
    return Core::Unexpected(std::move(error));
}
} // namespace Client::Platform::Sdl
