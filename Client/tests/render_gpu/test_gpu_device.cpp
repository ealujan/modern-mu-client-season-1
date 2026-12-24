#include "Render/Gpu/GpuDevice.h"

#include "Core/Expected.h"
#include "Platform/VSyncMode.h"
#include "Render/RendererChoice.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>

namespace Client::Render::Gpu
{
namespace
{
// SDL_SetGPUSwapchainParameters refusing, as it does for a mode the window lacks. SDLCALL comes from
// SDL_begin_code.h, which no file can include on its own.
// NOLINTNEXTLINE(misc-include-cleaner)
bool SDLCALL RefuseTheParameters(SDL_GPUDevice* /*device*/, SDL_Window* /*window*/,
                                 SDL_GPUSwapchainComposition /*composition*/, SDL_GPUPresentMode /*mode*/)
{
    return SDL_SetError("modo rechazado");
}

[[nodiscard]] bool PresentsWithoutVSync(const GpuDevice& device)
{
    return SDL_WindowSupportsGPUPresentMode(device.Device(), device.Window(), SDL_GPU_PRESENTMODE_MAILBOX) ||
           SDL_WindowSupportsGPUPresentMode(device.Device(), device.Window(), SDL_GPU_PRESENTMODE_IMMEDIATE);
}
} // namespace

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

// The options panel's VSync while the game runs: the swapchain takes the present mode PresentModeFor gives, as Create
// does. Lavapipe's window has MAILBOX and IMMEDIATE.
TEST_F(GpuDeviceTest, VSyncOffWhileRunningPresentsWithoutVSync)
{
    const std::unique_ptr<GpuDevice> device = OpenDevice(GpuDeviceOptions{.vsync = Platform::VSyncMode::On});
    if (device == nullptr)
    {
        return;
    }
    if (!PresentsWithoutVSync(*device))
    {
        GTEST_SKIP() << "la ventana solo presenta con VSync";
    }

    device->SetVSync(Platform::VSyncMode::Off);

    EXPECT_EQ(device->VSync(), Platform::VSyncMode::Off);
    EXPECT_EQ(device->VSyncNote(), "");
}

TEST_F(GpuDeviceTest, VSyncOnWhileRunningPresentsWithVSync)
{
    const std::unique_ptr<GpuDevice> device = OpenDevice(GpuDeviceOptions{.vsync = Platform::VSyncMode::Off});
    if (device == nullptr)
    {
        return;
    }

    device->SetVSync(Platform::VSyncMode::On);

    EXPECT_EQ(device->VSync(), Platform::VSyncMode::On);
    EXPECT_EQ(device->VSyncNote(), "");
}

TEST_F(GpuDeviceTest, AdaptiveWhileRunningIsVSyncWithItsNote)
{
    const std::unique_ptr<GpuDevice> device = OpenDevice(GpuDeviceOptions{.vsync = Platform::VSyncMode::Off});
    if (device == nullptr)
    {
        return;
    }

    device->SetVSync(Platform::VSyncMode::Adaptive);

    EXPECT_EQ(device->VSync(), Platform::VSyncMode::On);
    EXPECT_EQ(device->VSyncNote(), "SDL GPU no tiene VSync adaptativo: se usa VSync");
}

// A mode SDL refuses leaves the swapchain as it was: the old VSync stays, and the note says why.
TEST_F(GpuDeviceTest, AModeSdlRefusesKeepsTheOldOneWithTheReason)
{
    const std::unique_ptr<GpuDevice> device = OpenDevice(GpuDeviceOptions{.vsync = Platform::VSyncMode::On});
    if (device == nullptr)
    {
        return;
    }

    device->SetVSync(Platform::VSyncMode::Off, &RefuseTheParameters);

    EXPECT_EQ(device->VSync(), Platform::VSyncMode::On);
    EXPECT_EQ(device->VSyncNote(), "SDL GPU no aceptó el modo de presentación: modo rechazado");
}
} // namespace Client::Render::Gpu
