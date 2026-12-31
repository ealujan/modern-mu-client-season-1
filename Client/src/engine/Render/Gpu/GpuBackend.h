#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "GpuApi.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFrameTarget.h"
#include "Render/Gpu/GpuScreenReader.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/IRenderBackend.h"
#include "Render/ITextureStore.h"
#include "Render/RenderScale.h"
#include "Render/SceneEffects.h"

#include <SDL3/SDL_video.h>
#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The SDL GPU device as a render backend (ADR 0034): the texture table, the frame target and the screen reader over a
// device that claimed the window. The window and the clock must outlive it.
namespace Client::Render::Gpu
{
class GPU_API GpuBackend final : public IRenderBackend
{
public:
    // Fails, naming it, when the device or the texture table cannot be made. `pixelSize` is the drawing area the frame
    // follows; `renderScalePercent` and `sharpnessPercent`, [Video] RenderScale and Sharpness, go to the frame target.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuBackend>, std::string>
    Create(SDL_Window* window, const GpuDeviceOptions& options, std::function<Core::PixelSize()> pixelSize,
           Core::IClock& clock, Core::Log& log, int renderScalePercent = MaxRenderScalePercent,
           int sharpnessPercent = MinSharpnessPercent);

    GpuBackend(const GpuBackend&) = delete;
    GpuBackend& operator=(const GpuBackend&) = delete;
    GpuBackend(GpuBackend&&) = delete;
    GpuBackend& operator=(GpuBackend&&) = delete;
    ~GpuBackend() override;

    // `SDL GPU: <driver>`, and `GPU: <device name>` where SDL names the device.
    [[nodiscard]] std::vector<std::string> Describe() const override;
    [[nodiscard]] Platform::VSyncMode VSync() const override;
    [[nodiscard]] const std::string& VSyncNote() const override;
    void SetVSync(Platform::VSyncMode vsync) override;
    // Before OpenFrames, the frame target is made with them; after it, the frame target takes them.
    void SetSceneScale(int renderScalePercent, int sharpnessPercent) override;
    // As SetSceneScale. The first ones make their pipelines, and one that cannot be made logs why.
    void SetSceneEffects(const SceneEffects& effects) override;
    [[nodiscard]] bool DrawsSceneEffects() const override;
    // Does nothing: the frame follows the pixelSize that Create got.
    void Resize(Core::PixelSize size) override;
    // Clears the swapchain texture to the color and presents it. SDL's errors are logged.
    void PresentColor(const glm::vec3& color) override;
    [[nodiscard]] ITextureStore& Textures() override;
    // Before OpenFrames it reads nothing (an empty screen); after it, what the frame drew.
    [[nodiscard]] Frame::IScreenReader& ScreenReader() override;
    [[nodiscard]] Core::Expected<FrameDevices, std::string> OpenFrames(Frame::RasterizerFactory fonts) override;
    [[nodiscard]] Frame::FrameCounts TakeCounts() override;
    // The frame target's GpuFrameFailures::Lost; none before OpenFrames.
    [[nodiscard]] std::optional<std::string> Failure() const override;

private:
    // The screen reader before the frame target exists.
    class NoScreenReader final : public Frame::IScreenReader
    {
    public:
        [[nodiscard]] std::vector<std::uint8_t> ReadTheScreen(Core::PixelSize screen) override;
    };

    GpuBackend(std::unique_ptr<GpuDevice> device, std::unique_ptr<GpuTextureTable> textures,
               std::function<Core::PixelSize()> pixelSize, Core::IClock& clock, Core::Log& log);

    std::function<Core::PixelSize()> m_pixelSize;
    Core::IClock& m_clock;
    Core::Log& m_log;
    int m_renderScale = MaxRenderScalePercent;
    int m_sharpness = MinSharpnessPercent;
    SceneEffects m_effects;
    // In the reverse order of their destruction: the screen reader goes first, then the frame target, which holds the
    // table's textures (and their samplers), then the table, and the device last.
    std::unique_ptr<GpuDevice> m_device;
    std::unique_ptr<GpuTextureTable> m_textures;
    std::unique_ptr<GpuFrameTarget> m_frame;
    NoScreenReader m_noScreenReader;
    std::unique_ptr<GpuScreenReader> m_screenReader;
};
} // namespace Client::Render::Gpu
