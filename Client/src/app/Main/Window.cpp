#include "Main/Window.h"

#include "App/Config.h"
#include "App/IScreen.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/DisplayModes.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/SdlLog.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Platform/WindowPlan.h"
#include "Render/InterfaceScale.h"
#include "Render/ScreenLayout.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace Client::Main
{
namespace
{
// What the display offers, read the same way at the start and when the options change the screen.
// The warning about the monitor's modes is for the start: the options read the display again at each screen change and
// would repeat it.
App::DisplayOffer ReadTheDisplay(const Platform::Sdl::SdlContext& sdl, Core::Log* warnings)
{
    App::DisplayOffer offer;
    if (auto modes = Platform::Sdl::MonitorResolutions(sdl); modes.HasValue())
    {
        offer.monitorModes = std::move(modes).Value();
    }
    else if (warnings != nullptr)
    {
        warnings->Warning("{}: valen solo las resoluciones comunes", modes.Error());
    }
    if (auto desktop = Platform::Sdl::DesktopResolution(sdl); desktop.HasValue())
    {
        offer.desktop = desktop.Value();
    }
    return offer;
}

std::optional<Platform::WindowPlan> PlanTheWindow(const Platform::Sdl::SdlContext& sdl, const App::ClientConfig& config,
                                                  Core::Log& log)
{
    const App::DisplayOffer offer = ReadTheDisplay(sdl, &log);
    auto plan =
        Platform::WindowPlanFor(config.displayMode, {config.width, config.height}, offer.desktop, offer.monitorModes);
    if (!plan.HasValue())
    {
        log.Error("[Video] {}", plan.Error());
        return std::nullopt;
    }
    return plan.Value();
}

void WarnIfCapped(const Platform::WindowPlan& plan, Core::Log& log)
{
    if (!plan.aboveTheMaximum)
    {
        return;
    }
    log.Warning("[Video] {} × {} pasa el tope de {} × {}: queda {} a {} × {}", plan.aboveTheMaximum->width,
                plan.aboveTheMaximum->height, Platform::MaxResolution.width, Platform::MaxResolution.height,
                Platform::DisplayModeName(plan.mode), plan.size.width, plan.size.height);
}

// The size the window got, which the frame reads, and the scales it picks (ADR 0031).
void LogTheScreen(const Platform::Sdl::Window& window, Platform::DisplayMode mode, Core::Log& log)
{
    const Core::PixelSize size = window.PixelSize();
    const Render::ScreenLayout layout = Render::ScreenLayout::For(size);
    log.Info("window: {} {} × {}, s = {}, interfaz {} %: ventanas {}, hud {}", Platform::DisplayModeName(mode),
             size.width, size.height, layout.FitScale(), Render::InterfaceScalePercent(), layout.WindowsScale(),
             layout.HudScale());
}

std::optional<Platform::Sdl::Window> OpenWindow(const Platform::Sdl::SdlContext& sdl, const App::ClientConfig& config,
                                                Platform::Sdl::WindowGraphics graphics, Core::Log& log)
{
    const std::optional<Platform::WindowPlan> plan = PlanTheWindow(sdl, config, log);
    if (!plan)
    {
        return std::nullopt;
    }
    WarnIfCapped(*plan, log);
    // Resolve always sets the VSync: On if not given.
    const Platform::Sdl::WindowOptions options{.width = plan->size.width,
                                               .height = plan->size.height,
                                               .vsync = config.vsync.value_or(Platform::VSyncMode::On),
                                               .mode = plan->mode,
                                               .graphics = graphics};
    auto created = Platform::Sdl::Window::Create(sdl, options);
    if (!created.HasValue())
    {
        log.Error("{}", created.Error());
        return std::nullopt;
    }
    Platform::Sdl::Window window = std::move(created).Value();
    LogTheScreen(window, plan->mode, log);
    return window;
}
} // namespace

std::unique_ptr<GameWindow> GameWindow::Open(const App::ClientConfig& config, Platform::Sdl::WindowGraphics graphics,
                                             Core::Log& log)
{
    auto sdl = Platform::Sdl::SdlContext::Create();
    if (!sdl.HasValue())
    {
        log.Error("{}", sdl.Error());
        return nullptr;
    }
    auto opened = std::make_unique<GameWindow>(std::move(sdl).Value(), log);
    std::optional<Platform::Sdl::Window> window = OpenWindow(*opened->m_sdl, config, graphics, log);
    if (!window)
    {
        return nullptr;
    }
    opened->m_window.emplace(std::move(*window));
    return opened;
}

GameWindow::GameWindow(std::unique_ptr<Platform::Sdl::SdlContext> sdl, Core::Log& log)
    : m_sdl(std::move(sdl)), m_log(log), m_sdlLog(log)
{
}

Platform::Sdl::Window& GameWindow::Window()
{
    return *m_window;
}

App::DisplayOffer GameWindow::ReadDisplay() const
{
    return ReadTheDisplay(*m_sdl, nullptr);
}

Core::Status GameWindow::ChangeScreen(const Platform::WindowPlan& plan)
{
    auto changed = m_window->ChangeScreen(plan);
    if (changed.HasValue())
    {
        LogTheScreen(*m_window, plan.mode, m_log);
    }
    return changed;
}

Core::PixelSize GameWindow::PixelSize() const
{
    return m_window->PixelSize();
}

std::vector<Platform::Resolution> GameWindow::Resolutions() const
{
    std::vector<Platform::Resolution> monitorModes;
    if (auto modes = Platform::Sdl::MonitorResolutions(*m_sdl); modes.HasValue())
    {
        monitorModes = std::move(modes).Value();
    }
    return Platform::ValidResolutions(monitorModes);
}

int LoopMaxFps(const App::ClientConfig& config, Platform::VSyncMode vsync, Core::Log& log)
{
    const int maxFps = App::EffectiveMaxFps(config.maxFps, vsync);
    if (config.maxFps != maxFps)
    {
        log.Info("el tope de FPS no se usa con VSync {}: el swap ya frena al refresco",
                 Platform::Sdl::VSyncModeName(vsync));
    }
    return maxFps;
}
} // namespace Client::Main
