#include "App/RendererPlan.h"

#include "Core/Log.h"
#include "Render/RendererChoice.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace Client::App
{
namespace
{
std::string_view KindLabel(Render::RendererKind kind)
{
    return kind == Render::RendererKind::Gpu ? "SDL GPU" : "OpenGL";
}

// The reason of a try that failed: a warning if another kind follows, the error if not.
void LogTheFailure(Render::RendererKind kind, Render::GpuDriver driver, const std::string& reason,
                   const Render::RendererKind* next, Core::Log& log)
{
    if (next != nullptr)
    {
        log.Warning("{} no abrió ({}): sigue con {}", KindLabel(kind), reason, KindLabel(*next));
        return;
    }
    if (kind == Render::RendererKind::Gpu)
    {
        const std::string_view name = Render::GpuDriverName(driver);
        log.Error("SDL GPU ({}) no abrió: {}", name.empty() ? "auto" : name, reason);
        return;
    }
    log.Error("OpenGL no abrió: {}", reason);
}
} // namespace

RendererPlan PlanTheRenderer(Render::RendererKind asked)
{
    switch (asked)
    {
    case Render::RendererKind::OpenGl:
        return {{Render::RendererKind::OpenGl}};
    case Render::RendererKind::Gpu:
        return {{Render::RendererKind::Gpu}};
    case Render::RendererKind::Auto:
        break;
    }
    // SDL GPU draws by default; OpenGL is the fallback for a machine where it does not start.
    return {{Render::RendererKind::Gpu, Render::RendererKind::OpenGl}};
}

std::optional<Render::RendererKind> OpenTheFirst(const RendererPlan& plan, const RendererOpener& open,
                                                 Render::GpuDriver driver, Core::Log& log)
{
    for (std::size_t index = 0; index < plan.tries.size(); ++index)
    {
        const Render::RendererKind kind = plan.tries[index];
        const auto opened = open(kind);
        if (opened.HasValue())
        {
            return kind;
        }
        const bool hasNext = index + 1 < plan.tries.size();
        LogTheFailure(kind, driver, opened.Error(), hasNext ? &plan.tries[index + 1] : nullptr, log);
    }
    return std::nullopt;
}
} // namespace Client::App
