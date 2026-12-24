#include "Render/Gpu/GpuShaders.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/RendererChoice.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <string>
#include <utility>

namespace Client::Render::Gpu
{
using GpuShadersTest = Tests::GpuWindowTest;

TEST_F(GpuShadersTest, EveryProgramLoadsOnLavapipe)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    const std::unique_ptr<GpuDevice> device = OpenDevice(options);
    if (device == nullptr)
    {
        return;
    }

    constexpr std::array programs{GpuProgram::SpriteVertex,       GpuProgram::SpriteFragment,
                                  GpuProgram::GuiVertex,          GpuProgram::GuiFragment,
                                  GpuProgram::ModelVertex,        GpuProgram::ModelFragment,
                                  GpuProgram::SkinnedModelVertex, GpuProgram::FullscreenVertex,
                                  GpuProgram::FsrEasuFragment,    GpuProgram::FsrRcasFragment};
    for (const GpuProgram program : programs)
    {
        Core::Expected<GpuShader, std::string> shader = CreateGpuShader(*device, program);
        ASSERT_TRUE(shader.HasValue()) << shader.Error();
        EXPECT_NE(shader.Value().Get(), nullptr);
    }
}

TEST_F(GpuShadersTest, AShaderIsMovableAndOwnsItsHandle)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    const std::unique_ptr<GpuDevice> device = OpenDevice(options);
    if (device == nullptr)
    {
        return;
    }

    Core::Expected<GpuShader, std::string> made = CreateGpuShader(*device, GpuProgram::SpriteVertex);
    ASSERT_TRUE(made.HasValue()) << made.Error();
    GpuShader first = std::move(made.Value());
    const SDL_GPUShader* handle = first.Get();
    const GpuShader second = std::move(first);

    EXPECT_EQ(second.Get(), handle);
    EXPECT_EQ(first.Get(), nullptr); // NOLINT(bugprone-use-after-move): a moved shader is empty by contract
}
} // namespace Client::Render::Gpu
