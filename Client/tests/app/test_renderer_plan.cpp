#include "App/RendererPlan.h"

#include "Render/RendererChoice.h"

#include <gtest/gtest.h>

#include <vector>

// The backends to try, in order, for each renderer the player can ask for.
namespace
{
using Client::App::PlanTheRenderer;
using Client::Render::RendererKind;

TEST(RendererPlanTest, OpenGlTriesOnlyOpenGl)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::OpenGl).tries, std::vector{RendererKind::OpenGl});
}

TEST(RendererPlanTest, GpuTriesOnlyTheGpu)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Gpu).tries, std::vector{RendererKind::Gpu});
}

TEST(RendererPlanTest, AutoTriesTheGpuThenOpenGl)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Auto).tries, (std::vector{RendererKind::Gpu, RendererKind::OpenGl}));
}
} // namespace
