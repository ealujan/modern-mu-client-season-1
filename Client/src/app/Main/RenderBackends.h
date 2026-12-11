#pragma once

#include "App/Config.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Platform/Sdl/Window.h"
#include "Render/IRenderBackend.h"

#include <memory>

// The one place that knows which graphics API draws: the composition root's choice of backend.
namespace Client::Main
{
// The OpenGL backend of the window. If the driver refused the VSync asked for, it warns and goes on, since the logic
// still runs at 25 steps per second and the drawing, faster. nullptr on an error, which goes to the log. The window and
// the clock outlive it.
[[nodiscard]] std::unique_ptr<Render::IRenderBackend>
OpenRenderBackend(const App::ClientConfig& config, Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log);
} // namespace Client::Main
