#include "Main/RenderBackends.h"

#include "App/Config.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Render/Gl/GlBackend.h"
#include "Render/IRenderBackend.h"

#include <memory>
#include <utility>

namespace Client::Main
{
std::unique_ptr<Render::IRenderBackend>
OpenRenderBackend(const App::ClientConfig& config, Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log)
{
    auto backend = Render::Gl::GlBackend::Create(window, clock, log);
    if (!backend.HasValue())
    {
        log.Error("{}", backend.Error());
        return nullptr;
    }
    // Resolve always sets the VSync: On if not given.
    const Platform::VSyncMode asked = config.vsync.value_or(Platform::VSyncMode::On);
    if (backend.Value()->VSync() != asked)
    {
        log.Warning("VSync: se pidió {} y quedó {}: {}", Platform::Sdl::VSyncModeName(asked),
                    Platform::Sdl::VSyncModeName(backend.Value()->VSync()), backend.Value()->VSyncError());
    }
    return std::move(backend).Value();
}
} // namespace Client::Main
