#include "App/RendererPlan.h"

#include "Core/Log.h"
#include "Render/RendererChoice.h"

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Client::App
{
namespace
{
// "SDL GPU" with the automatic driver, "SDL GPU (vulkan)" with a named one, or "OpenGL".
std::string Label(const RendererTry& tried)
{
    if (tried.kind != Render::RendererKind::Gpu)
    {
        return "OpenGL";
    }
    const std::string_view name = Render::GpuDriverName(tried.driver);
    return name.empty() ? std::string("SDL GPU") : std::format("SDL GPU ({})", name);
}

// The reason of a try that failed: a warning if another try follows, the error if not.
void LogTheFailure(const RendererTry& tried, const std::string& reason, const RendererTry* next, Core::Log& log)
{
    if (next != nullptr)
    {
        log.Warning("{} no abrió ({}): sigue con {}", Label(tried), reason, Label(*next));
        return;
    }
    if (tried.kind == Render::RendererKind::Gpu)
    {
        const std::string_view name = Render::GpuDriverName(tried.driver);
        log.Error("SDL GPU ({}) no abrió: {}", name.empty() ? "auto" : name, reason);
        return;
    }
    log.Error("OpenGL no abrió: {}", reason);
}

// The SDL GPU tries: a named driver alone; the automatic one, Vulkan first on Windows and then SDL's own pick.
std::vector<RendererTry> GpuTries(Render::GpuDriver driver, GpuHost host)
{
    const RendererTry asked{Render::RendererKind::Gpu, driver};
    if (driver != Render::GpuDriver::Auto || host != GpuHost::Windows)
    {
        return {asked};
    }
    return {RendererTry{Render::RendererKind::Gpu, Render::GpuDriver::Vulkan}, asked};
}
} // namespace

RendererPlan PlanTheRenderer(Render::RendererKind asked, Render::GpuDriver driver, GpuHost host)
{
    switch (asked)
    {
    case Render::RendererKind::OpenGl:
        return {{RendererTry{Render::RendererKind::OpenGl}}};
    case Render::RendererKind::Gpu:
        return {GpuTries(driver, host)};
    case Render::RendererKind::Auto:
        break;
    }
    // SDL GPU draws by default; OpenGL is the fallback for a machine where it does not start.
    RendererPlan plan{GpuTries(driver, host)};
    plan.tries.push_back(RendererTry{Render::RendererKind::OpenGl});
    return plan;
}

std::optional<RendererTry> OpenTheFirst(const RendererPlan& plan, const RendererOpener& open, Core::Log& log)
{
    for (std::size_t index = 0; index < plan.tries.size(); ++index)
    {
        const RendererTry& tried = plan.tries[index];
        const auto opened = open(tried);
        if (opened.HasValue())
        {
            return tried;
        }
        const bool hasNext = index + 1 < plan.tries.size();
        LogTheFailure(tried, opened.Error(), hasNext ? &plan.tries[index + 1] : nullptr, log);
    }
    return std::nullopt;
}
} // namespace Client::App
