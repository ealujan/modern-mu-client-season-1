#pragma once

#include "Render/RendererChoice.h"

#include <vector>

// Which backends to try, in order, given what the player asked for.
namespace Client::App
{
struct RendererPlan
{
    // Never empty and never Auto: the first that opens runs.
    std::vector<Render::RendererKind> tries;
};

[[nodiscard]] RendererPlan PlanTheRenderer(Render::RendererKind asked);
} // namespace Client::App
