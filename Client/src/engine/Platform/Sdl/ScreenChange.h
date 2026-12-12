#pragma once

#include "Core/Expected.h"
#include "Platform/WindowPlan.h"
#include "PlatformApi.h"

#include <SDL3/SDL_video.h>

#include <cstdint>
#include <functional>
#include <string>

// What Window::ChangeScreen does to the SDL window, apart so a test can make one step fail. Only Window and its tests
// include it.
namespace Client::Platform::Sdl
{
// The SDL calls that change the window, in the order a plan takes them.
enum class ScreenStep : std::uint8_t
{
    LeaveFullscreen,
    Resize,
    Move,
    SetFullscreenMode,
    EnterFullscreen,
};

// Says true for a step that must fail without being tried; empty in the game.
using RefuseStep = std::function<bool(ScreenStep)>;

// Puts the window in the plan's screen: Windowed leaves fullscreen and takes the size, centered on its display;
// Borderless covers the desktop; Fullscreen takes the display's closest mode. Waits for the window manager. When any
// step fails the window gets back the fullscreen flag, fullscreen mode, size and position it had, and the error is
// the step's own.
[[nodiscard]] PLATFORM_API Core::Expected<void, std::string> ChangeScreenOf(SDL_Window* window, const WindowPlan& plan,
                                                                            const RefuseStep& refuse = {});
} // namespace Client::Platform::Sdl
