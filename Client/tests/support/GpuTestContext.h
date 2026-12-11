#pragma once

#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/Window.h"
#include "Render/Gpu/GpuDevice.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>

// What the render_gpu/ device tests share: SDL and a window without graphics for the GPU device to claim. Header-only,
// so no support library is needed.
namespace Client::Tests
{
// With "1", a test that cannot open a GPU device fails instead of skipping: the CI's Xvfb step sets it, so that a
// broken lavapipe does not leave the tests silently skipped.
inline constexpr const char* RequireGpuVariable = "MU_CLIENT_REQUIRE_GPU";

// Only "1" asks for a GPU.
[[nodiscard]] inline bool IsGpuRequired(const std::optional<std::string>& value)
{
    return value.has_value() && *value == "1";
}

// Skips the calling test, or fails it with the reason when MU_CLIENT_REQUIRE_GPU is 1. Call it from a void function
// of the test, as SetUp or the body, with the result of a failed open.
inline void SkipOrFailWithoutGpu(const std::string& reason)
{
    if (IsGpuRequired(Core::ReadEnvironmentVariable(RequireGpuVariable)))
    {
        FAIL() << RequireGpuVariable << "=1 y no se pudo abrir un dispositivo de SDL GPU: " << reason;
    }
    GTEST_SKIP() << "sin dispositivo de SDL GPU (" << reason << "): test salteado; con " << RequireGpuVariable
                 << "=1 falla";
}

// SDL and a window with no graphics of its own. The window is declared after SDL, so it is destroyed first.
class GpuWindowTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Core::Expected<std::unique_ptr<Platform::Sdl::SdlContext>, std::string> sdl =
            Platform::Sdl::SdlContext::Create();
        if (!sdl.HasValue())
        {
            SkipOrFailWithoutGpu(sdl.Error());
            return;
        }
        m_sdl = std::move(sdl).Value();
        Platform::Sdl::WindowOptions options;
        options.graphics = Platform::Sdl::WindowGraphics::None;
        Core::Expected<Platform::Sdl::Window, std::string> window = Platform::Sdl::Window::Create(*m_sdl, options);
        if (!window.HasValue())
        {
            SkipOrFailWithoutGpu(window.Error());
            return;
        }
        m_window.emplace(std::move(window).Value());
    }

    // Skips or fails like SetUp when the device cannot be made; the caller returns when it is null.
    [[nodiscard]] std::unique_ptr<Render::Gpu::GpuDevice> OpenDevice(const Render::Gpu::GpuDeviceOptions& options)
    {
        Core::Expected<std::unique_ptr<Render::Gpu::GpuDevice>, std::string> device =
            Render::Gpu::GpuDevice::Create(m_window->Handle(), options);
        if (!device.HasValue())
        {
            SkipOrFailWithoutGpu(device.Error());
            return nullptr;
        }
        return std::move(device).Value();
    }

    std::unique_ptr<Platform::Sdl::SdlContext> m_sdl;
    std::optional<Platform::Sdl::Window> m_window;
};
} // namespace Client::Tests
