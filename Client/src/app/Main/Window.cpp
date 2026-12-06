#include "Main/Window.h"

#include "App/Config.h"
#include "Core/Log.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/DisplayModes.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/SdlLog.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"

#include <cstdio>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace Client::Main
{
namespace
{
void PrintGlInfo(const Platform::Sdl::GlFunctions& gl)
{
    std::printf("MuRet Client\n");
    std::printf("GL_VERSION:  %s\n", Platform::Sdl::GlString(gl, GL_VERSION));
    std::printf("GL_RENDERER: %s\n", Platform::Sdl::GlString(gl, GL_RENDERER));
    std::fflush(stdout);
}

bool CheckResolution(const Platform::Sdl::SdlContext& sdl, const App::ClientConfig& config, Core::Log& log)
{
    std::vector<Platform::Resolution> monitorModes;
    auto modes = Platform::Sdl::MonitorResolutions(sdl);
    if (modes.HasValue())
    {
        monitorModes = std::move(modes).Value();
    }
    else
    {
        log.Warning("{}: valen solo las resoluciones del original", modes.Error());
    }
    const Platform::Resolution resolution{config.width, config.height};
    if (Platform::IsValidResolution(resolution, monitorModes))
    {
        return true;
    }
    log.Error("[Video] {} × {} no es una resolución que valga: van las del original y las del monitor ({})",
              resolution.width, resolution.height, Platform::DescribeValidResolutions(monitorModes));
    return false;
}

std::optional<Platform::Sdl::Window> OpenWindow(const Platform::Sdl::SdlContext& sdl, const App::ClientConfig& config,
                                                Core::Log& log)
{
    if (!CheckResolution(sdl, config, log))
    {
        return std::nullopt;
    }
    // Resolve always sets the VSync: On in smooth pacing and Off in original, if not given.
    const Platform::Sdl::WindowOptions options{
        .width = config.width, .height = config.height, .vsync = config.vsync.value_or(Platform::VSyncMode::On)};
    auto created = Platform::Sdl::Window::Create(sdl, options);
    if (!created.HasValue())
    {
        log.Error("{}", created.Error());
        return std::nullopt;
    }
    Platform::Sdl::Window window = std::move(created).Value();
    PrintGlInfo(window.Gl());
    if (window.VSync() != options.vsync)
    {
        log.Warning("VSync: se pidió {} y quedó {}: {}", Platform::Sdl::VSyncModeName(options.vsync),
                    Platform::Sdl::VSyncModeName(window.VSync()), window.VSyncError());
    }
    return window;
}
} // namespace

std::unique_ptr<GameWindow> GameWindow::Open(const App::ClientConfig& config, Core::Log& log)
{
    auto sdl = Platform::Sdl::SdlContext::Create();
    if (!sdl.HasValue())
    {
        log.Error("{}", sdl.Error());
        return nullptr;
    }
    auto opened = std::make_unique<GameWindow>(std::move(sdl).Value(), log);
    std::optional<Platform::Sdl::Window> window = OpenWindow(*opened->m_sdl, config, log);
    if (!window)
    {
        return nullptr;
    }
    opened->m_window.emplace(std::move(*window));
    return opened;
}

GameWindow::GameWindow(std::unique_ptr<Platform::Sdl::SdlContext> sdl, Core::Log& log)
    : m_sdl(std::move(sdl)), m_sdlLog(log)
{
}

Platform::Sdl::Window& GameWindow::Window()
{
    return *m_window;
}

int LoopMaxFps(const App::ClientConfig& config, const Platform::Sdl::Window& window, Core::Log& log)
{
    const int maxFps = App::EffectiveMaxFps(config.maxFps, window.VSync());
    if (config.maxFps != maxFps)
    {
        log.Info("el tope de FPS no se usa con VSync {}: el swap ya frena al refresco",
                 Platform::Sdl::VSyncModeName(window.VSync()));
    }
    return maxFps;
}
} // namespace Client::Main
