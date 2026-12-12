#pragma once

#include "App/SceneStartup.h"
#include "App/Startup.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Diagnostics/CrashReporter.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/Window.h"
#include "Render/IRenderBackend.h"

#include <vector>

// WinMain's loop and its frame (0x63945d, 0x637700), once the window is open: Main's exit code.
namespace Client::Main
{
// With a data folder: the devices (the backend's texture table, frame and screen reading, the audio, the clipboard and,
// with a host, the socket and the obfuscation), then the GameClient, and the loop with text input while the scene asks
// for it. An error before the loop, or a scene that cannot enter, closes with EXIT_FAILURE and the error in the log;
// the OK of a notice that closes the game (Q-C69) and the GameServer's order (Q-C106) close with EXIT_SUCCESS, at the
// end of the frame they arrive in. `crashReporter`, if any, is told when a crash may be uploaded (GameClientOptions).
// `sizes` are the resolutions the options offer (GameWindow::Resolutions); what they save goes to the config the game
// started with.
[[nodiscard]] int RunScenes(const App::Startup& startup, const App::SceneStartup& scenes, Platform::Sdl::Window& window,
                            std::vector<Platform::Resolution> sizes, Render::IRenderBackend& backend,
                            Core::IClock& clock, Core::Log& log, Diagnostics::ICrashReporter* crashReporter);

// Without data (the CI): the CL3.2 test scene, without network, because a host requires the data folder.
[[nodiscard]] int RunTheTestScene(const App::Startup& startup, Platform::Sdl::Window& window,
                                  Render::IRenderBackend& backend, Core::IClock& clock, Core::Log& log);
} // namespace Client::Main
