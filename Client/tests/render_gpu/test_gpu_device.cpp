#include "Render/Gpu/GpuDevice.h"
#include "Render/RendererChoice.h"
#include "support/GpuTestContext.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>

namespace Client::Render::Gpu
{
using GpuDeviceTest = Tests::GpuWindowTest;

TEST_F(GpuDeviceTest, ClaimsAWindowOnLavapipe)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    const std::unique_ptr<GpuDevice> device = OpenDevice(options);
    if (device == nullptr)
    {
        return;
    }

    EXPECT_EQ(device->Driver(), "vulkan");
    EXPECT_EQ(device->ShaderFormat(), SDL_GPU_SHADERFORMAT_SPIRV);
    EXPECT_NE(device->SwapchainFormat(), SDL_GPU_TEXTUREFORMAT_INVALID);
    EXPECT_NE(device->Device(), nullptr);
}

TEST_F(GpuDeviceTest, AnUnavailableDriverNamesIt)
{
    GpuDeviceOptions options;
    options.driver = GpuDriver::Metal;

    const Core::Expected<std::unique_ptr<GpuDevice>, std::string> device =
        GpuDevice::Create(m_window->Handle(), options);

    ASSERT_FALSE(device.HasValue());
    EXPECT_NE(device.Error().find("metal"), std::string::npos) << device.Error();
}
} // namespace Client::Render::Gpu
