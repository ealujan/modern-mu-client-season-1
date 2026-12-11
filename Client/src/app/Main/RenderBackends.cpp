#include "Main/RenderBackends.h"

#include "App/Config.h"
#include "App/RendererPlan.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Main/Window.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Render/Gl/GlBackend.h"
#include "Render/Gpu/GpuBackend.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/IRenderBackend.h"
#include "Render/RenderScale.h"
#include "Render/RendererChoice.h"

#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Main
{
namespace
{
// What GpuBackend::Describe starts its first line with, before the driver SDL got.
constexpr std::string_view DescribeDriverPrefix = "SDL GPU: ";

// The reason of a window that did not open: GameWindow::Open logged the details.
constexpr std::string_view WindowFailed = "la ventana no abrió";

// What each try returns: the backend, or why it did not open.
struct Tried
{
    std::unique_ptr<GameWindow> window;
    std::unique_ptr<Render::IRenderBackend> backend;
    std::string reason;
};

std::string_view KindLabel(Render::RendererKind kind)
{
    return kind == Render::RendererKind::Gpu ? "SDL GPU" : "OpenGL";
}

// The driver SDL got, from the first line of Describe: the GPU backend does not name it elsewhere.
std::string DriverOf(const Render::IRenderBackend& backend)
{
    const std::string first = backend.Describe().front();
    return first.starts_with(DescribeDriverPrefix) ? first.substr(DescribeDriverPrefix.size()) : first;
}

Tried TryOpenGl(const App::ClientConfig& config, Core::IClock& clock, Core::Log& log)
{
    Tried tried;
    tried.window = GameWindow::Open(config, Platform::Sdl::WindowGraphics::OpenGl, log);
    if (!tried.window)
    {
        tried.reason = WindowFailed;
        return tried;
    }
    auto backend = Render::Gl::GlBackend::Create(tried.window->Window(), clock, log);
    if (!backend.HasValue())
    {
        tried.reason = backend.Error();
        return tried;
    }
    tried.backend = std::move(backend).Value();
    return tried;
}

Tried TryGpu(const App::ClientConfig& config, Core::IClock& clock, Core::Log& log)
{
    Tried tried;
    tried.window = GameWindow::Open(config, Platform::Sdl::WindowGraphics::None, log);
    if (!tried.window)
    {
        tried.reason = WindowFailed;
        return tried;
    }
    Platform::Sdl::Window& window = tried.window->Window();
    Render::Gpu::GpuDeviceOptions options;
    options.driver = config.gpuDriver;
    // Resolve always sets the VSync: On if not given.
    options.vsync = config.vsync.value_or(Platform::VSyncMode::On);
    auto backend = Render::Gpu::GpuBackend::Create(
        window.Handle(), options, [&window] { return window.PixelSize(); }, clock, log, config.renderScale,
        config.sharpness);
    if (!backend.HasValue())
    {
        tried.reason = backend.Error();
        return tried;
    }
    tried.backend = std::move(backend).Value();
    return tried;
}

// The window and the backend of one kind. On failure the window closes here, with SDL: the next try starts fresh.
std::optional<Graphics> Try(Render::RendererKind kind, const App::ClientConfig& config, Core::IClock& clock,
                            Core::Log& log, std::string& reason)
{
    Tried tried = kind == Render::RendererKind::Gpu ? TryGpu(config, clock, log) : TryOpenGl(config, clock, log);
    reason = std::move(tried.reason);
    if (!tried.backend)
    {
        return std::nullopt;
    }
    return Graphics{std::move(tried.window), std::move(tried.backend)};
}

void LogWhatRuns(Render::RendererKind kind, const App::ClientConfig& config, const Render::IRenderBackend& backend,
                 Core::Log& log)
{
    if (kind == Render::RendererKind::Gpu)
    {
        log.Info("Renderer: SDL GPU ({}), experimental", DriverOf(backend));
    }
    else
    {
        log.Info("Renderer: OpenGL");
        if (config.renderScale < Render::MaxRenderScalePercent)
        {
            log.Warning("la escala de render ({} %) es de SDL GPU: con OpenGL el 3D se dibuja al 100 %",
                        config.renderScale);
        }
        if (config.sharpness > Render::MinSharpnessPercent)
        {
            log.Warning("la nitidez ({} %) es de SDL GPU: con OpenGL el 3D se dibuja sin FSR", config.sharpness);
        }
    }
    // Resolve always sets the VSync: On if not given.
    const Platform::VSyncMode asked = config.vsync.value_or(Platform::VSyncMode::On);
    if (backend.VSync() != asked)
    {
        log.Warning("VSync: se pidió {} y quedó {}: {}", Platform::Sdl::VSyncModeName(asked),
                    Platform::Sdl::VSyncModeName(backend.VSync()), backend.VSyncNote());
    }
}

void PrintTheStart(const Render::IRenderBackend& backend)
{
    std::printf("MuRet Client\n");
    for (const std::string& line : backend.Describe())
    {
        std::printf("%s\n", line.c_str());
    }
    std::fflush(stdout);
}

// The reason of a try that failed: a warning if another kind follows, the error if not.
void LogTheFailure(Render::RendererKind kind, const App::ClientConfig& config, const std::string& reason,
                   const Render::RendererKind* next, Core::Log& log)
{
    if (next != nullptr)
    {
        log.Warning("{} no abrió ({}): sigue con {}", KindLabel(kind), reason, KindLabel(*next));
        return;
    }
    if (kind == Render::RendererKind::Gpu)
    {
        const std::string_view driver = Render::GpuDriverName(config.gpuDriver);
        log.Error("SDL GPU ({}) no abrió: {}", driver.empty() ? "auto" : driver, reason);
        return;
    }
    log.Error("OpenGL no abrió: {}", reason);
}
} // namespace

std::optional<Graphics> OpenGraphics(const App::ClientConfig& config, Core::IClock& clock, Core::Log& log)
{
    const App::RendererPlan plan = App::PlanTheRenderer(config.renderer);
    for (std::size_t index = 0; index < plan.tries.size(); ++index)
    {
        const Render::RendererKind kind = plan.tries[index];
        std::string reason;
        std::optional<Graphics> graphics = Try(kind, config, clock, log, reason);
        if (graphics)
        {
            LogWhatRuns(kind, config, *graphics->backend, log);
            PrintTheStart(*graphics->backend);
            return graphics;
        }
        const bool hasNext = index + 1 < plan.tries.size();
        LogTheFailure(kind, config, reason, hasNext ? &plan.tries[index + 1] : nullptr, log);
    }
    return std::nullopt;
}
} // namespace Client::Main
