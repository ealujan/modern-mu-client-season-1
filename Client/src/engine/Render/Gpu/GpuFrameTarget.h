#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "GpuApi.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/IWorldView.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuStreamBuffer.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace Client::Render::Gpu
{
class GpuDevice;
class GpuTextureTable;
class GpuTexture;

// GlFrameCounts' counts for --stats, with the time the frame waited for a swapchain texture in place of the swap's.
struct GpuFrameCounts
{
    std::uint64_t frames = 0;
    std::uint64_t modelFlushes = 0;
    std::uint64_t modelVertices = 0;
    std::uint64_t modelDraws = 0;
    std::uint64_t spriteFlushes = 0;
    std::uint64_t spriteVertices = 0;
    std::uint64_t spriteDraws = 0;
    std::uint64_t renderPasses = 0;
    Core::Duration acquireWait{};
    // SDL_SubmitGPUCommandBuffer, which presents: on Mesa's lavapipe, where the CPU draws what the frame recorded.
    Core::Duration submitTime{};
};

// GlFrameTarget on SDL GPU. A frame records into one command buffer: each flush uploads its vertices in a copy pass and
// draws them in a render pass of its own, which loads what the frame drew before (the first one clears). The swapchain
// texture is taken at the first flush, so a discarded frame that drew nothing presents nothing.
class GPU_API GpuFrameTarget final : public Frame::IFrameTarget
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuFrameTarget>, std::string>
    Create(GpuDevice& device, GpuTextureTable& textures, Frame::RasterizerFactory fonts,
           std::function<Core::PixelSize()> screen, Core::Log& log);

    GpuFrameTarget(const GpuFrameTarget&) = delete;
    GpuFrameTarget& operator=(const GpuFrameTarget&) = delete;
    GpuFrameTarget(GpuFrameTarget&&) = delete;
    GpuFrameTarget& operator=(GpuFrameTarget&&) = delete;
    ~GpuFrameTarget() override;

    void SetBackground(const glm::vec3& color) override;
    Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override;
    void Present() override;
    void Discard() override;

    [[nodiscard]] const Render::Text::ITextMeasure& TextMeasure() const;
    [[nodiscard]] GpuFrameCounts TakeCounts();

private:
    GpuFrameTarget(GpuDevice& device, GpuTextureTable& textures, GpuPipelines pipelines,
                   std::function<Core::PixelSize()> screen, Core::Log& log);
    void FlushSprites();
    void FlushModels();
    // Takes this frame's swapchain texture, waiting for it, and sizes the depth texture to it. False: no texture
    // (a minimized window), and the frame draws nothing.
    [[nodiscard]] bool TakeTheSwapchain();
    [[nodiscard]] SDL_GPURenderPass* BeginPass(bool withDepth, bool clearDepth);
    void DrawSprites();
    void DrawModels();
    [[nodiscard]] const GpuTexture* FindTexture(std::optional<TextureSlot> slot, bool& missing);
    void EndTheFrame(bool present);

    GpuDevice& m_device;
    GpuTextureTable& m_textures;
    GpuPipelines m_pipelines;
    std::function<Core::PixelSize()> m_screen;
    Core::Log& m_log;
    GpuStreamBuffer m_spriteVertices;
    GpuStreamBuffer m_modelVertices;
    SDL_GPUTexture* m_depth = nullptr;
    Core::PixelSize m_depthSize{};
    glm::vec3 m_background{0.0f, 0.0f, 0.0f};
    SDL_GPUCommandBuffer* m_commands = nullptr;
    SDL_GPUTexture* m_swapchain = nullptr;
    Core::PixelSize m_target{};
    bool m_tookSwapchain = false;
    bool m_colorCleared = false;
    bool m_depthCleared = false;
    SpriteBatch m_sprites;
    ModelBatch m_models;
    std::unique_ptr<Frame::SceneText> m_text;
    Frame::EmptyWorldView m_world;
    std::optional<Frame::SceneCanvas> m_canvas;
    std::unordered_set<std::uint16_t> m_warnedSlots;
    GpuFrameCounts m_counts;
};

// SDL GPU's screenshots are not in the spike: a black picture of the screen's size.
class GPU_API GpuScreenReader final : public Frame::IScreenReader
{
public:
    [[nodiscard]] std::vector<std::uint8_t> ReadTheScreen(Core::PixelSize screen) override;
};
} // namespace Client::Render::Gpu
