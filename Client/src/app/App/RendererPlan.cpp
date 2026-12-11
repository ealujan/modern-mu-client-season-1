#include "App/RendererPlan.h"

#include "Render/RendererChoice.h"

namespace Client::App
{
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
    // The GPU is experimental but the better bet; OpenGL is what always worked.
    return {{Render::RendererKind::Gpu, Render::RendererKind::OpenGl}};
}
} // namespace Client::App
