#include "App/RendererPlan.h"

#include "Render/RendererChoice.h"

#include <gtest/gtest.h>

#include <string>

// What renders for each renderer the player can ask for: until the GPU backend draws, OpenGL.
namespace
{
using Client::App::PlanTheRenderer;
using Client::Render::RendererKind;
using Client::Render::RendererKindName;

TEST(RendererPlanTest, RunsOpenGlUntilTheGpuBackendDraws)
{
    for (const RendererKind asked : {RendererKind::Gpu, RendererKind::Auto})
    {
        const auto plan = PlanTheRenderer(asked);
        EXPECT_EQ(plan.runs, RendererKind::OpenGl);
        EXPECT_NE(plan.note.find(std::string(RendererKindName(asked))), std::string::npos) << plan.note;
    }

    const auto opengl = PlanTheRenderer(RendererKind::OpenGl);
    EXPECT_EQ(opengl.runs, RendererKind::OpenGl);
    EXPECT_TRUE(opengl.note.empty());
}
} // namespace
