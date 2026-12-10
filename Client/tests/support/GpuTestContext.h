#pragma once

#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/Window.h"
#include "Render/Gpu/GpuDevice.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_log.h>
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

// SDL 3.4.18 logs these at WARN whenever a D3D12 device opens in debug mode. They report the machine (no PIX runtime,
// an old D3D12 runtime), not a call of ours, so GpuMessages does not count them. Matched by their fixed leading text;
// the list is SDL 3.4.18's and may need a refresh with a new SDL.
inline constexpr std::array<std::string_view, 2> SdlEnvironmentWarnings = {
    "WinPixEventRuntime.dll is not available",
    "CheckFeatureSupport for UnrestrictedBufferTextureCopyPitchSupported failed",
};

[[nodiscard]] inline bool IsSdlEnvironmentWarning(std::string_view message)
{
    for (const std::string_view warning : SdlEnvironmentWarnings)
    {
        if (message.starts_with(warning))
        {
            return true;
        }
    }
    return false;
}

// While alive, keeps the messages that SDL logs in SDL_LOG_CATEGORY_GPU at SDL_LOG_PRIORITY_WARN or above: the warnings
// and errors of SDL's GPU backends, which is where a validation problem shows up. SDL drops the warnings of that
// category by default (its priority is ERROR), so the priority is raised to WARN meanwhile. Every message goes on to
// the output function it replaced, and both settings come back when the object is destroyed. SDL may log from another
// thread, so the list is guarded.
class GpuMessages
{
public:
    GpuMessages() : m_previousPriority(SDL_GetLogPriority(SDL_LOG_CATEGORY_GPU))
    {
        SDL_GetLogOutputFunction(&m_previousOutput, &m_previousUserData);
        SDL_SetLogPriority(SDL_LOG_CATEGORY_GPU, SDL_LOG_PRIORITY_WARN);
        SDL_SetLogOutputFunction(&GpuMessages::Output, this);
    }

    ~GpuMessages()
    {
        SDL_SetLogOutputFunction(m_previousOutput, m_previousUserData);
        SDL_SetLogPriority(SDL_LOG_CATEGORY_GPU, m_previousPriority);
    }

    GpuMessages(const GpuMessages&) = delete;
    GpuMessages& operator=(const GpuMessages&) = delete;
    GpuMessages(GpuMessages&&) = delete;
    GpuMessages& operator=(GpuMessages&&) = delete;

    // The kept messages, in the order SDL logged them. Read them when nothing else is logging.
    [[nodiscard]] const std::vector<std::string>& Messages() const
    {
        return m_messages;
    }

private:
    // SDLCALL comes from SDL_begin_code.h, which no file can include on its own.
    // NOLINTNEXTLINE(misc-include-cleaner)
    static void SDLCALL Output(void* userData, int category, SDL_LogPriority priority, const char* message)
    {
        auto* self = static_cast<GpuMessages*>(userData);
        if (category == SDL_LOG_CATEGORY_GPU && priority >= SDL_LOG_PRIORITY_WARN && !IsSdlEnvironmentWarning(message))
        {
            const std::lock_guard lock(self->m_mutex);
            self->m_messages.emplace_back(message);
        }
        if (self->m_previousOutput != nullptr)
        {
            self->m_previousOutput(self->m_previousUserData, category, priority, message);
        }
    }

    SDL_LogPriority m_previousPriority;
    SDL_LogOutputFunction m_previousOutput = nullptr;
    void* m_previousUserData = nullptr;
    std::mutex m_mutex;
    std::vector<std::string> m_messages;
};

// D3D12 wants a texture download's row pitch (and offset) aligned to 256 bytes; any other pitch makes SDL warn and
// copy through a temporary buffer.
inline constexpr std::uint32_t RowPitchAlignment = 256;
inline constexpr std::uint32_t RgbaBytes = 4;

// What a texture holds, as RGBA rows from the top, with no padding: copied down through a transfer buffer (rows padded
// to RowPitchAlignment, the padding stripped here) and waited for. Empty when SDL refuses a step (SDL's own message is
// then in the log).
[[nodiscard]] inline std::vector<std::uint8_t> DownloadTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture,
                                                               std::uint32_t width, std::uint32_t height)
{
    const std::uint32_t rowBytes = width * RgbaBytes;
    const std::uint32_t pitch = (rowBytes + RowPitchAlignment - 1) / RowPitchAlignment * RowPitchAlignment;
    const std::uint32_t size = pitch * height;
    SDL_GPUTransferBufferCreateInfo bufferInfo{};
    bufferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    bufferInfo.size = size;
    SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(device, &bufferInfo);
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (buffer == nullptr || commands == nullptr)
    {
        return {};
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion source{};
    source.texture = texture;
    source.w = width;
    source.h = height;
    source.d = 1;
    SDL_GPUTextureTransferInfo target{};
    target.transfer_buffer = buffer;
    target.offset = 0;
    target.pixels_per_row = pitch / RgbaBytes;
    target.rows_per_layer = height;
    SDL_DownloadFromGPUTexture(copy, &source, &target);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    std::vector<std::uint8_t> pixels;
    if (fence != nullptr && SDL_WaitForGPUFences(device, true, &fence, 1))
    {
        const void* mapped = SDL_MapGPUTransferBuffer(device, buffer, false);
        if (mapped != nullptr)
        {
            const auto* rows = static_cast<const std::uint8_t*>(mapped);
            pixels.resize(static_cast<std::size_t>(rowBytes) * height);
            for (std::uint32_t row = 0; row < height; ++row)
            {
                std::memcpy(pixels.data() + static_cast<std::size_t>(row) * rowBytes,
                            rows + static_cast<std::size_t>(row) * pitch, rowBytes);
            }
            SDL_UnmapGPUTransferBuffer(device, buffer);
        }
    }
    if (fence != nullptr)
    {
        SDL_ReleaseGPUFence(device, fence);
    }
    SDL_ReleaseGPUTransferBuffer(device, buffer);
    return pixels;
}

// SDL and a window with no graphics of its own, and a GpuMessages that fails the test at the end when SDL logged a GPU
// warning or error. A test that overrides TearDown calls GpuWindowTest::TearDown after releasing what it made.
class GpuWindowTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_messages.emplace();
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

    // Closes the window and SDL, so that their messages count too, and fails when there are any. A skipped test keeps
    // its skip: a machine without a GPU logs warnings of its own.
    void TearDown() override
    {
        m_window.reset();
        m_sdl.reset();
        if (!IsSkipped() && m_messages.has_value() && !m_messages->Messages().empty())
        {
            std::string joined;
            for (const std::string& message : m_messages->Messages())
            {
                joined += "\n  " + message;
            }
            ADD_FAILURE() << "SDL registró mensajes de GPU (advertencias o errores):" << joined;
        }
        m_messages.reset();
    }

    // Declared first, so it is destroyed last and sees the messages of everything below.
    std::optional<GpuMessages> m_messages;
    std::unique_ptr<Platform::Sdl::SdlContext> m_sdl;
    std::optional<Platform::Sdl::Window> m_window;
};
} // namespace Client::Tests
