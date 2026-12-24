#pragma once

#include "App/Config.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Main/Window.h"
#include "Render/Frame/SceneText.h"
#include "Render/IRenderBackend.h"

#include <memory>
#include <optional>

// The one place that knows which graphics API draws: the composition root's choice of window and backend.
namespace Client::Main
{
// The window and the backend that draws in it. The backend is declared after the window, so it closes first.
struct Graphics
{
    std::unique_ptr<GameWindow> window;
    std::unique_ptr<Render::IRenderBackend> backend;
};

// For each backend the renderer plan tries, in order, a window with that backend's graphics, the backend and, with
// `fonts` (the game's; the test scene has none), its frames: the first that opens whole runs, so a GPU whose pipelines
// or text fail falls back as one whose device does not open. A failure with another backend left warns with the reason,
// closes the whole GameWindow (a fresh SDL and window for the next try: a Vulkan surface does not live on an OpenGL
// window, nor a GL context on one without SDL_WINDOW_OPENGL) and goes on; the last one is an error. It logs which one
// runs, warns if the driver refused the VSync (the logic still runs at 25 steps per second and the drawing, faster),
// and prints the start lines on stdout. nullopt on an error, which goes to the log. The clock outlives it.
[[nodiscard]] std::optional<Graphics> OpenGraphics(const App::ClientConfig& config,
                                                   const std::optional<Render::Frame::RasterizerFactory>& fonts,
                                                   Core::IClock& clock, Core::Log& log);
} // namespace Client::Main
