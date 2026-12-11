#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "GpuApi.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IWorldView.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuVertexRing.h"
#include "Render/ModelBatch.h"
#include "Render/RenderScale.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace Client::Render::Gpu
{
class GpuDevice;
class GpuTexture;
class GpuTextureTable;

// GlFrameTarget on SDL GPU (spec § 3, The frame). A flush adds its batch to a GpuFrameQueue; Present replays the queue
// in one command buffer: a copy pass with both kinds of vertices, the queue's render passes in order into the frame's
// own color and depth textures, and a blit of the color to the window's swapchain texture. The frame's first render
// pass clears the color to the background and the depth to 1, as GlFrameTarget's BeginFrame does; a later one that
// starts with a 3D pass's depth clear clears the depth alone. The textures follow the drawing area (screen()): a
// 0 × 0 area has none, and its frames draw nothing. The device and the texture table outlive it: the queue holds the
// table's textures, whose samplers the table owns.
class GPU_API GpuFrameTarget final : public Frame::IFrameTarget
{
public:
    // The error names what failed to be made (a pipeline, the fonts) and why. `renderScalePercent` is [Video]
    // RenderScale: under MaxRenderScalePercent the scene before SceneCanvas::endScene is drawn at that share of the
    // area and stretched to it, and each area's size is logged once. `sharpnessPercent` is [Video] Sharpness.
    static Core::Expected<std::unique_ptr<GpuFrameTarget>, std::string>
    Create(GpuDevice& device, GpuTextureTable& textures, Frame::RasterizerFactory fonts,
           std::function<Core::PixelSize()> screen, Core::IClock& clock, Core::Log& log,
           int renderScalePercent = MaxRenderScalePercent, int sharpnessPercent = MinSharpnessPercent);

    GpuFrameTarget(const GpuFrameTarget&) = delete;
    GpuFrameTarget& operator=(const GpuFrameTarget&) = delete;
    GpuFrameTarget(GpuFrameTarget&&) = delete;
    GpuFrameTarget& operator=(GpuFrameTarget&&) = delete;
    // Drops the queue's textures, then releases the frame's; SDL frees them once the GPU is done with them.
    ~GpuFrameTarget() override;

    void SetBackground(const glm::vec3& color) override;
    Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override;
    // A swapchain texture that does not come (a minimized window) leaves the frame drawn but not shown. SDL's errors
    // are logged.
    void Present() override;
    void Discard() override;

    // GlFrameTarget::TextMeasure.
    [[nodiscard]] const Render::Text::ITextMeasure& TextMeasure() const;

    // The counts so far; the next ones start from zero. The draws are the queue's, after merging; presentTime is the
    // wait for the swapchain texture and the submit; the GPU's time stays at zero.
    [[nodiscard]] Frame::FrameCounts TakeCounts();

    // What the frame drew so far, as IScreenReader::ReadTheScreen gives it: the queue is replayed and submitted, the
    // color downloaded and waited for, and the rest of the frame draws over it. The `screen` rectangle is read from the
    // bottom left, as glReadPixels; empty for a 0 size. The error names the step that failed and SDL's reason.
    Core::Expected<std::vector<std::uint8_t>, std::string> ReadBack(Core::PixelSize screen);

private:
    // The vertex buffers a replay's draws read.
    struct VertexBindings
    {
        SDL_GPUBufferBinding sprites{};
        SDL_GPUBufferBinding models{};
    };

    // What a render pass has set so far, so that a draw sets only what changed.
    struct PassState;
    // The textures a render pass draws into, the frame's or the scene's, and how it starts.
    struct PassTarget;

    // Where the render scale's mark left the frame. Open until its first replay; then Stretched when the replay drew
    // the scene at the render scale and stretched it, or Unscaled when it came before the mark (a later mark does
    // nothing, and the frame is drawn whole at the window's size).
    enum class SceneState : std::uint8_t
    {
        Open,
        Stretched,
        Unscaled,
    };

    GpuFrameTarget(GpuDevice& device, GpuTextureTable& textures, GpuPipelines pipelines,
                   SDL_GPUTextureFormat depthFormat, std::function<Core::PixelSize()> screen, Core::IClock& clock,
                   Core::Log& log);

    // Adds the batch to the queue and empties it, keeping its state.
    void FlushSprites();
    // Adds the 3D pass batch to the queue and empties it, keeping the same pass.
    void FlushModels();
    // The canvas's endScene: with the scene's textures and an open frame, what was drawn so far is the scene.
    void EndScene();
    // The queue's lookups: the slot's texture, and its warning once per slot, in GlSpriteRenderer's and
    // GlModelRenderer's words.
    [[nodiscard]] std::shared_ptr<const GpuTexture> FindSpriteTexture(TextureSlot slot);
    [[nodiscard]] std::shared_ptr<const GpuTexture> FindModelTexture(TextureSlot slot);

    // Makes the color and depth textures again when the area changed. A failure is logged once, and the frames of that
    // area draw nothing.
    void FollowTheDrawingArea(Core::PixelSize area);
    void FollowTheBackground();
    // Releases the scene's textures too.
    void ReleaseTargets();
    [[nodiscard]] bool HasTargets() const;
    // The scene's color and depth at the render scale of the frame's area; none at 100 %. A failure is logged and the
    // frames are drawn whole at the window's size.
    void MakeTheSceneTargets();
    void FollowTheSceneBackground();
    void ReleaseTheSceneTargets();
    [[nodiscard]] bool HasSceneTargets() const;

    // Replays the queue into the command buffer, and submits it after a blit to the swapchain texture.
    void DrawToTheWindow();
    void Blit(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* swapchain, std::uint32_t width,
              std::uint32_t height) const;
    // The whole scene color onto the whole frame color, with a linear filter.
    void Stretch(SDL_GPUCommandBuffer* commands) const;

    // Records the queue into the command buffer: a copy pass with its vertices, then its render passes. A frame whose
    // area was not cleared yet gets one render pass, even with nothing queued.
    Core::Expected<void, std::string> Replay(SDL_GPUCommandBuffer* commands);
    Core::Expected<VertexBindings, std::string> UploadVertices(SDL_GPUCommandBuffer* commands);
    void RecordPass(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued, const VertexBindings& vertices);
    // The scene's passes into the scene's textures, the stretch, and the interface's passes over it with the depth
    // cleared (MuMain's rule below 100 %).
    void ReplayScaled(SDL_GPUCommandBuffer* commands, const VertexBindings& vertices, std::size_t sceneEnd);
    // Each pass into `target`, the first as `target` says and the rest loading; none queued records one empty pass.
    void RecordPasses(SDL_GPUCommandBuffer* commands, std::span<const GpuQueuedPass> passes,
                      const VertexBindings& vertices, PassTarget target);
    // False, after logging, when the pass cannot begin.
    bool RecordPassInto(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued, const VertexBindings& vertices,
                        const PassTarget& target);
    void RecordDraw(const GpuQueuedDraw& draw, PassState& state);
    // Null after logging, once per key, that the pipeline could not be made.
    [[nodiscard]] SDL_GPUGraphicsPipeline* PipelineOf(const GpuQueuedDraw& draw);

    // ReadBack's command buffer: the replay, which empties the queue, and the download of the `screen` rectangle into
    // `download`, rows `pitch` bytes apart; waited for.
    Core::Expected<void, std::string> ReplayAndDownload(SDL_GPUTransferBuffer* download, Core::PixelSize screen,
                                                        std::uint32_t pitch);

    GpuDevice& m_device;
    GpuTextureTable& m_textures;
    GpuPipelines m_pipelines;
    SDL_GPUTextureFormat m_depthFormat;
    std::function<Core::PixelSize()> m_screen;
    Core::IClock& m_clock;
    Core::Log& m_log;
    int m_renderScale = MaxRenderScalePercent;
    int m_sharpness = MinSharpnessPercent;
    GpuVertexRing m_spriteVertices;
    GpuVertexRing m_modelVertices;
    // The area the textures were made for; null textures when it is 0 × 0 or making them failed.
    Core::PixelSize m_area{};
    SDL_GPUTexture* m_color = nullptr;
    SDL_GPUTexture* m_depth = nullptr;
    glm::vec3 m_background{0.0f, 0.0f, 0.0f};
    // The background m_color was made to clear to (D3D12 wants the texture's clear value to match).
    glm::vec3 m_colorBackground{0.0f, 0.0f, 0.0f};
    // The background BeginFrame saw: GL clears with the color set before the frame.
    glm::vec3 m_frameBackground{0.0f, 0.0f, 0.0f};
    // Whether a replay of this frame (a ReadBack's) cleared its color and depth already: the next replay loads them.
    bool m_cleared = false;
    // The render scale's textures, ScaledSize(m_area, m_renderScale); null at 100 %, for a 0 × 0 area, or when making
    // them failed.
    Core::PixelSize m_sceneArea{};
    SDL_GPUTexture* m_sceneColor = nullptr;
    SDL_GPUTexture* m_sceneDepth = nullptr;
    glm::vec3 m_sceneBackground{0.0f, 0.0f, 0.0f};
    SceneState m_sceneState = SceneState::Open;
    GpuFrameQueue m_queue;
    GpuTextureLookup m_spriteLookup;
    GpuTextureLookup m_modelLookup;
    std::set<std::uint16_t> m_warnedSpriteSlots;
    std::set<std::uint16_t> m_warnedModelSlots;
    std::vector<ModelPipelineKey> m_failedModelPipelines;
    SpriteBatch m_sprites;
    ModelBatch m_models;
    // After the batch, which its drawer holds.
    std::unique_ptr<Frame::SceneText> m_text;
    Frame::EmptyWorldView m_world;
    std::optional<Frame::SceneCanvas> m_canvas;
    Frame::FrameCounts m_counts;
};
} // namespace Client::Render::Gpu
