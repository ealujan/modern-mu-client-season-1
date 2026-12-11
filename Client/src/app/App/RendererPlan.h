#pragma once

#include "Render/RendererChoice.h"

#include <string>

// What renders, given what the player asked for. There is no SDL GPU backend that draws yet (P4), so every choice
// runs OpenGL.
namespace Client::App
{
struct RendererPlan
{
    Render::RendererKind runs;
    // Why it is not what was asked, in Spanish, for the log. Empty when it is.
    std::string note;
};

[[nodiscard]] RendererPlan PlanTheRenderer(Render::RendererKind asked);
} // namespace Client::App
