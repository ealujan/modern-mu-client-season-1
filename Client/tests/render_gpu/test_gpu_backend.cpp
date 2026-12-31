#include "Render/Gpu/GpuBackend.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/IRenderBackend.h"
#include "Render/RenderScale.h"
#include "Render/RendererChoice.h"
#include "Render/SceneEffects.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GpuTestContext.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
constexpr int Side = 16;
constexpr std::size_t RgbBytes = 3;
constexpr std::uint8_t RedOfBackground = 51;
constexpr std::uint8_t GreenOfBackground = 102;
constexpr std::uint8_t BlueOfBackground = 153;
constexpr Core::Duration FrameClock{};
// What the frame target logs when it draws the scene at half the Side × Side area.
constexpr std::string_view HalfScaleLine = "[info] escala de render: 50 % (8 × 8 de 16 × 16)";
// What it logs when it starts to draw the scene with its effects.
constexpr std::string_view EffectsLine = "[info] Scene effects: on";

Core::Expected<std::unique_ptr<Text::IGlyphRasterizer>, std::string> FakeFonts(const ScreenLayout&)
{
    return std::unique_ptr<Text::IGlyphRasterizer>(std::make_unique<Tests::FakeGlyphRasterizer>(1, 1));
}

// The driver SDL picks for the platform, as the client's Auto does (D3D12 on Windows), with SDL's validation on.
GpuDeviceOptions ValidatedPlatformDriver()
{
    GpuDeviceOptions options;
    options.validation = true;
    return options;
}

class GpuBackendTest : public Tests::GpuWindowTest
{
protected:
    // Null after skipping or failing the test, as OpenDevice.
    [[nodiscard]] std::unique_ptr<GpuBackend> OpenBackend(const GpuDeviceOptions& options = ValidatedPlatformDriver())
    {
        if (!m_window.has_value())
        {
            return nullptr;
        }
        auto backend =
            GpuBackend::Create(m_window->Handle(), options, [] { return Core::PixelSize{Side, Side}; }, m_clock, m_log);
        if (!backend.HasValue())
        {
            Tests::SkipOrFailWithoutGpu(backend.Error());
            return nullptr;
        }
        return std::move(backend).Value();
    }

    Platform::Sdl::SdlClock m_clock;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
};

TEST_F(GpuBackendTest, DescribesTheDriver)
{
    // Vulkan by name, without validation: on Windows its validation layer only comes with the Vulkan SDK.
    GpuDeviceOptions options;
    options.driver = GpuDriver::Vulkan;
    options.validation = false;
    const auto backend = OpenBackend(options);
    if (backend == nullptr)
    {
        return;
    }

    const std::vector<std::string> lines = backend->Describe();

    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "SDL GPU: vulkan");
}

TEST_F(GpuBackendTest, OpensTheFramesOnce)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }

    const auto first = backend->OpenFrames(FakeFonts);
    const auto second = backend->OpenFrames(FakeFonts);

    ASSERT_TRUE(first.HasValue());
    ASSERT_TRUE(second.HasValue());
    EXPECT_EQ(&first.Value().frame, &second.Value().frame);
}

TEST_F(GpuBackendTest, PresentsAColor)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }

    backend->PresentColor({0.2f, 0.4f, 0.6f});

    EXPECT_EQ(m_sink.levels.size(), 0U) << "PresentColor logged an error";
}

TEST_F(GpuBackendTest, ReadsWhatTheFrameDrew)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }
    const auto frames = backend->OpenFrames(FakeFonts);
    ASSERT_TRUE(frames.HasValue());

    frames.Value().frame.SetBackground({0.2f, 0.4f, 0.6f});
    frames.Value().frame.BeginFrame(FrameClock);
    frames.Value().frame.Present();
    const std::vector<std::uint8_t> pixels = backend->ScreenReader().ReadTheScreen({Side, Side});

    ASSERT_EQ(pixels.size(), static_cast<std::size_t>(Side) * Side * RgbBytes);
    for (std::size_t pixel = 0; pixel < pixels.size(); pixel += RgbBytes)
    {
        ASSERT_EQ(pixels[pixel], RedOfBackground);
        ASSERT_EQ(pixels[pixel + 1], GreenOfBackground);
        ASSERT_EQ(pixels[pixel + 2], BlueOfBackground);
    }
}

// The options panel's VSync while the game runs reaches the device (GpuDevice::SetVSync).
TEST_F(GpuBackendTest, VSyncWhileRunningReachesTheDevice)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }

    backend->SetVSync(Platform::VSyncMode::Adaptive);

    EXPECT_EQ(backend->VSync(), Platform::VSyncMode::On);
    EXPECT_EQ(backend->VSyncNote(), "SDL GPU no tiene VSync adaptativo: se usa VSync");
}

// The options panel's render scale while the game runs: the frame target logs the scene's size when it takes it.
TEST_F(GpuBackendTest, ASceneScaleSetBeforeTheFramesOpenReachesThem)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }

    backend->SetSceneScale(MinRenderScalePercent, MinSharpnessPercent);
    const auto frames = backend->OpenFrames(FakeFonts);
    ASSERT_TRUE(frames.HasValue());
    frames.Value().frame.BeginFrame(FrameClock);
    frames.Value().frame.Present();

    EXPECT_EQ(std::ranges::count(m_sink.lines, HalfScaleLine), 1);
}

TEST_F(GpuBackendTest, ASceneScaleSetAfterTheFramesOpenReachesTheNextFrame)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }
    const auto frames = backend->OpenFrames(FakeFonts);
    ASSERT_TRUE(frames.HasValue());

    backend->SetSceneScale(MinRenderScalePercent, MinSharpnessPercent);
    frames.Value().frame.BeginFrame(FrameClock);
    frames.Value().frame.Present();

    EXPECT_EQ(std::ranges::count(m_sink.lines, HalfScaleLine), 1);
}

TEST_F(GpuBackendTest, SceneEffectsSetBeforeTheFramesOpenReachThem)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }
    EXPECT_TRUE(backend->DrawsSceneEffects());

    backend->SetSceneEffects(EverySceneEffect);
    const auto frames = backend->OpenFrames(FakeFonts);
    ASSERT_TRUE(frames.HasValue());
    frames.Value().frame.BeginFrame(FrameClock);
    frames.Value().frame.Present();

    EXPECT_EQ(std::ranges::count(m_sink.lines, EffectsLine), 1);
}

TEST_F(GpuBackendTest, SceneEffectsSetAfterTheFramesOpenReachTheNextFrame)
{
    const auto backend = OpenBackend();
    if (backend == nullptr)
    {
        return;
    }
    const auto frames = backend->OpenFrames(FakeFonts);
    ASSERT_TRUE(frames.HasValue());
    EXPECT_EQ(std::ranges::count(m_sink.lines, EffectsLine), 0);

    backend->SetSceneEffects(EverySceneEffect);
    frames.Value().frame.BeginFrame(FrameClock);
    frames.Value().frame.Present();

    EXPECT_EQ(std::ranges::count(m_sink.lines, EffectsLine), 1);
}
} // namespace
} // namespace Client::Render::Gpu
