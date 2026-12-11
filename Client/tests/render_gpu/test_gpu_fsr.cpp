#include "Render/Gpu/GpuFsr.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/RendererChoice.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>

namespace Client::Render::Gpu
{
using GpuFsrTest = Tests::GpuWindowTest;

// EASU's and RCAS's pipelines and samplers, for the frame's color format, with the validation layers watching.
TEST_F(GpuFsrTest, BuildsTheFsrPipelines)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    options.validation = true;
    const std::unique_ptr<GpuDevice> device = OpenDevice(options);
    if (device == nullptr)
    {
        return;
    }

    const Core::Expected<GpuFsr, std::string> fsr = GpuFsr::Create(*device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);

    ASSERT_TRUE(fsr.HasValue()) << fsr.Error();
}
} // namespace Client::Render::Gpu
