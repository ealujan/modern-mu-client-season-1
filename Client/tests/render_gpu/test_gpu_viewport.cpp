#include "Render/Gpu/GpuViewport.h"

#include "Core/PixelSize.h"

#include <SDL3/SDL_gpu.h>

#include <gtest/gtest.h>

// GL's bottom-left viewports as SDL GPU's top-left ones, on a target of the same size or of the render scale's.
namespace Client::Render::Gpu
{
namespace
{
void ExpectViewport(const SDL_GPUViewport& viewport, float x, float y, float w, float h)
{
    EXPECT_FLOAT_EQ(viewport.x, x);
    EXPECT_FLOAT_EQ(viewport.y, y);
    EXPECT_FLOAT_EQ(viewport.w, w);
    EXPECT_FLOAT_EQ(viewport.h, h);
    EXPECT_FLOAT_EQ(viewport.min_depth, 0.0f);
    EXPECT_FLOAT_EQ(viewport.max_depth, 1.0f);
}
} // namespace

TEST(GpuViewportTest, ScalesAGlViewportToTheTarget)
{
    const GpuViewport gl{.x = 0, .y = 0, .width = 320, .height = 240};

    ExpectViewport(ScaledViewportFromGl(gl, Core::PixelSize{.width = 640, .height = 480},
                                        Core::PixelSize{.width = 320, .height = 240}),
                   0.0f, 120.0f, 160.0f, 120.0f);
}

TEST(GpuViewportTest, KeepsFractions)
{
    const GpuViewport gl{.x = 1, .y = 1, .width = 3, .height = 3};

    ExpectViewport(
        ScaledViewportFromGl(gl, Core::PixelSize{.width = 4, .height = 4}, Core::PixelSize{.width = 2, .height = 2}),
        0.5f, 0.0f, 1.5f, 1.5f);
}

// 1366 × 768 at 75 % is 1025 × 576: the ratio is not 0.75, and the whole window must still be the whole scene.
TEST(GpuViewportTest, AFullViewportCoversTheWholeTarget)
{
    const GpuViewport gl{.x = 0, .y = 0, .width = 1366, .height = 768};

    const SDL_GPUViewport viewport = ScaledViewportFromGl(gl, Core::PixelSize{.width = 1366, .height = 768},
                                                          Core::PixelSize{.width = 1025, .height = 576});

    EXPECT_EQ(viewport.x, 0.0f);
    EXPECT_EQ(viewport.y, 0.0f);
    EXPECT_EQ(viewport.w, 1025.0f);
    EXPECT_EQ(viewport.h, 576.0f);
}

TEST(GpuViewportTest, MatchesViewportFromGlAtTheSameSize)
{
    const GpuViewport gl{.x = 0, .y = 108, .width = 1920, .height = 864};
    const Core::PixelSize window{.width = 1920, .height = 1080};

    const SDL_GPUViewport same = ViewportFromGl(gl, window.height);
    const SDL_GPUViewport scaled = ScaledViewportFromGl(gl, window, window);

    ExpectViewport(same, 0.0f, 108.0f, 1920.0f, 864.0f);
    ExpectViewport(scaled, same.x, same.y, same.w, same.h);
}
} // namespace Client::Render::Gpu
