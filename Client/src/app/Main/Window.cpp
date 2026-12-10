#include "Main/Window.h"

#include "App/Config.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/DisplayModes.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/SdlLog.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Platform/WindowPlan.h"
#include "Render/ScreenLayout.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string_view>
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

// The SDL GPU spike: MURET_RENDERER=gpu opens the window without OpenGL, for Render/Gpu (SceneRuns.cpp).
bool SpikeWantsSdlGpu()
{
    const char* renderer = std::getenv("MURET_RENDERER");
    return renderer != nullptr && std::string_view(renderer) == "gpu";
}

std::optional<Platform::WindowPlan> PlanTheWindow(const Platform::Sdl::SdlContext& sdl, const App::ClientConfig& config,
                                                  Core::Log& log)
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
    std::optional<Platform::Resolution> desktop;
    if (auto read = Platform::Sdl::DesktopResolution(sdl); read.HasValue())
    {
        desktop = read.Value();
    }
    auto plan = Platform::WindowPlanFor(config.displayMode, {config.width, config.height}, desktop, monitorModes);
    if (!plan.HasValue())
    {
        log.Error("[Video] {}", plan.Error());
        return std::nullopt;
    }
    return plan.Value();
}

// The size the window got, which the frame reads, and the scale it picks (ADR 0031).
void LogTheScreen(const Platform::Sdl::Window& window, Platform::DisplayMode mode, Core::Log& log)
{
    const Core::PixelSize size = window.PixelSize();
    const Render::ScreenLayout layout = Render::ScreenLayout::For(size);
    log.Info("window: {} {} × {}, s = {}", Platform::DisplayModeName(mode), size.width, size.height, layout.Scale());
}

std::optional<Platform::Sdl::Window> OpenWindow(const Platform::Sdl::SdlContext& sdl, const App::ClientConfig& config,
                                                Core::Log& log)
{
    const std::optional<Platform::WindowPlan> plan = PlanTheWindow(sdl, config, log);
    if (!plan)
    {
        return std::nullopt;
    }
    // Resolve always sets the VSync: On if not given.
    const Platform::Sdl::WindowOptions options{.width = plan->size.width,
                                               .height = plan->size.height,
                                               .vsync = config.vsync.value_or(Platform::VSyncMode::On),
                                               .mode = plan->mode,
                                               .graphics = SpikeWantsSdlGpu() ? Platform::Sdl::WindowGraphics::None
                                                                              : Platform::Sdl::WindowGraphics::OpenGl};
    auto created = Platform::Sdl::Window::Create(sdl, options);
    if (!created.HasValue())
    {
        log.Error("{}", created.Error());
        return std::nullopt;
    }
    Platform::Sdl::Window window = std::move(created).Value();
    if (window.HasGl())
    {
        PrintGlInfo(window.Gl());
    }
    LogTheScreen(window, plan->mode, log);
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
