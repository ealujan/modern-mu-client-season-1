#include "App/RendererPlan.h"

#include "Render/RendererChoice.h"

#include <format>
#include <string>

namespace Client::App
{
RendererPlan PlanTheRenderer(Render::RendererKind asked)
{
    if (asked == Render::RendererKind::OpenGl)
    {
        return {Render::RendererKind::OpenGl, {}};
    }
    return {Render::RendererKind::OpenGl,
            std::format("Renderer = {}: SDL GPU todavía no dibuja, corre OpenGL", Render::RendererKindName(asked))};
}
} // namespace Client::App
