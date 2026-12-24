#pragma once

#include "App/CommandLine.h"
#include "App/FrameStats.h"
#include "App/GameLoop.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Input/InputState.h"
#include "Platform/Sdl/Window.h"
#include "Platform/Sdl/WindowEvents.h"
#include "Render/IRenderBackend.h"

#include <functional>

// WinMain's loop (0x63945d) over SDL: the window's events, the backend's drawing area and one GameLoop frame per turn.
namespace Client::Main
{
// Until the window closes, --frames is reached or `stop` says not to go on. `afterFrame` runs after each frame, before
// `stop`. With --stats, the FPS and the steps per second on stdout, each line followed by `afterStats`. The input
// events `offer` takes (the interface's windows) do not reach `input`.
App::FrameStats RunWindowLoop(Platform::Sdl::Window& window, Render::IRenderBackend& backend, Core::IClock& clock,
                              App::GameLoop& loop, Input::InputState& input, const App::CommandLine& commandLine,
                              Core::Log& log, const std::function<bool()>& stop = {},
                              const std::function<void()>& afterFrame = {},
                              const std::function<void(const App::FrameStats&)>& afterStats = {},
                              const Platform::Sdl::InputOffer& offer = {});

// The frames and the steps the loop ran, on stdout.
void PrintFrames(const App::FrameStats& stats);
} // namespace Client::Main
