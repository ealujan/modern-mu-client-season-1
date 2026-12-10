#include "Render/Gpu/GpuDevice.h"

#include "Core/Expected.h"
#include "Render/RendererChoice.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>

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
    const std::string& error = device.Error();
    EXPECT_NE(error.find("metal"), std::string::npos) << error;
    // The error is the client's text, "(driver metal): ", then SDL's own reason: it must not end at the colon.
    const std::string::size_type reasonAt = error.find("): ");
    ASSERT_NE(reasonAt, std::string::npos) << error;
    EXPECT_GT(error.size(), reasonAt + 3) << error;
}
} // namespace Client::Render::Gpu
