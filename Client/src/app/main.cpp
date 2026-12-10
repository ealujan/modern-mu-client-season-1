#include "App/Config.h"
#include "App/LogOutputs.h"
#include "App/SceneStartup.h"
#include "App/Startup.h"
#include "CrashReports/CrashpadReporter.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/ILogSink.h"
#include "Core/StderrSink.h"
#include "FrontEnd/Credentials.h"
#include "Main/FontSearch.h"
#include "Main/HostDevices.h"
#include "Main/RenderBackends.h"
#include "Main/SceneRuns.h"
#include "Main/Window.h"
#include "Network/SocketApi.h"
#include "Platform/Sdl/BasePath.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/Sdl/Window.h"
#include "Render/IRenderBackend.h"

#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// Last: on Windows it defines main as SDL_main, so it reaches no other header. Nothing it brings in is named, and
// include-cleaner would flag it as unused.
#include <SDL3/SDL_main.h> // IWYU pragma: keep

// The client's entry point: WinMain's phases, one call each, with no logic of its own. The shutdown is the declaration
// order reversed, like the cleanups of WM_QUIT: the window with SDL, the network, the crash reports and, last, the log
// and its outputs, so that what closes earlier can write. A host requires the data folder (the keys are there), so the
// test scene never has network, and `Main --frames 60` runs the same without a server or data.
namespace
{
namespace App = Client::App;
namespace Core = Client::Core;
namespace Platform = Client::Platform;

// MuRet's own version, the one of --version: the project's, from CMake. The login's is App/GameVersion.h's.
#ifndef MU_VERSION
#error "MU_VERSION la define el CMake de Main"
#endif
constexpr std::string_view Version = MU_VERSION;

// The graphics API behind the window, and the start lines on stdout; nullptr if it did not open. Declared after the
// window, it closes first.
std::unique_ptr<Client::Render::IRenderBackend>
OpenAndDescribe(const App::ClientConfig& config, Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log)
{
    auto backend = Client::Main::OpenRenderBackend(config, window, clock, log);
    if (!backend)
    {
        return nullptr;
    }
    std::printf("MuRet Client\n");
    for (const std::string& line : backend->Describe())
    {
        std::printf("%s\n", line.c_str());
    }
    std::fflush(stdout);
    return backend;
}
} // namespace

// With SDL_main.h, on Windows SDL provides the real main and calls this one (which becomes SDL_main) with the
// arguments in UTF-8: SDL_RunApp builds them with GetCommandLineW and CommandLineToArgvW. Without it, argv arrives
// in the ANSI code page and what does not fit in it arrives replaced by "?". On Linux nothing changes.
int main(int argc, char* argv[])
{
    Core::StderrSink errorOutput;
    Core::Log startupLog(errorOutput, Core::LogLevel::Info);
    // MuRet's own phase, before SDL_Init: the command line and the config. Its errors go only to stderr.
    const std::span<char* const> arguments(argv, static_cast<std::size_t>(argc));
    auto commandLine = App::ParseArguments(arguments, Version);
    if (!commandLine.HasValue())
    {
        return App::PrintTheEarlyExit(commandLine.Error(), stdout, stderr);
    }
    const std::optional<App::Startup> startup =
        App::ReadStartup(std::move(commandLine).Value(), Platform::Sdl::ExecutableFolder(),
                         App::RawCommandLineOf(arguments), Client::FrontEnd::SystemEnvironment, startupLog);
    if (!startup)
    {
        return EXIT_FAILURE;
    }
    // The whole log, then what WinMain reads before scene 1 (0x61ee30) and, with a host, the system network.
    App::LogOutputs logs(errorOutput, App::LogPathOf(*startup));
    Core::Log& log = logs.Log();
    log.Info("MuRet Client arranca");
    // After the log, which a report attaches, and before the rest, so that it covers their shutdown too.
    const std::unique_ptr<Client::CrashReports::CrashpadReporter> crashReports =
        Client::CrashReports::StartCrashReports(*startup, startup->folder, log);
    std::optional<App::SceneStartup> scenes;
    if (startup->config.dataPath)
    {
        scenes = App::ReadSceneStartup(startup->config, Client::Main::PlatformFontSearch(), log);
        if (!scenes)
        {
            return EXIT_FAILURE;
        }
    }
    // Before SDL, so it closes after it: every socket must die before the NetworkInit.
    std::optional<Client::Network::SocketApi::NetworkInit> network;
    if (startup->server && !Client::Main::StartNetwork(network, log))
    {
        return EXIT_FAILURE;
    }
    // 0x4b90a0, 0x4b8ff0, 0x4b8e10: the options, the video mode, the window and its GL context.
    const std::unique_ptr<Client::Main::GameWindow> window = Client::Main::GameWindow::Open(startup->config, log);
    if (!window)
    {
        return EXIT_FAILURE;
    }
    Platform::Sdl::SdlClock clock;
    const std::unique_ptr<Client::Render::IRenderBackend> backend =
        OpenAndDescribe(startup->config, window->Window(), clock, log);
    if (!backend)
    {
        return EXIT_FAILURE;
    }
    // The loop and its frame (0x63945d, 0x637700): the game with a data folder, the CL3.2 test scene without it.
    if (scenes)
    {
        return Client::Main::RunScenes(*startup, *scenes, window->Window(), *backend, clock, log, crashReports.get());
    }
    return Client::Main::RunTheTestScene(*startup, window->Window(), *backend, clock, log);
}
