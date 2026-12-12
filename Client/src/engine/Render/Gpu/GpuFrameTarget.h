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
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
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
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
class GpuDevice;
class GpuTexture;
class GpuTextureTable;

// What a GpuFrameTarget's skinned draws may use; the defaults are the game's. A test gives less, to see the CPU
// expansion drawn instead.
struct GpuSkinningOptions
{
    // The most bytes of bone palettes a frame sends.
    std::size_t largestPaletteBytes = LargestRingBytes;
    GpuSkinnedMakers makers{};
};

// GlFrameTarget on SDL GPU (spec § 3, The frame). A flush adds its batch to a GpuFrameQueue; Present replays the queue
// in one command buffer: a copy pass with both kinds of vertices, the queue's render passes in order into the frame's
// own color and depth textures, and a blit of the color to the window's swapchain texture. The frame's first render
// pass clears the color to the background and the depth to 1, as GlFrameTarget's BeginFrame does; a later one that
// starts with a 3D pass's depth clear clears the depth alone. The textures follow the drawing area (screen()): a
// 0 × 0 area has none, and its frames draw nothing. The device and the texture table outlive it: the queue holds the
// table's textures, whose samplers the table owns.
// A skinned draw is skinned in SkinnedModel.vert.hlsl: its mesh's corners stay on the GPU (GpuSkinnedMeshes) and the
// copy pass sends the frame's bone palettes with the vertices. A flush draws its skinned draws from their CPU expansion
// (Render::ExpandSkinnedDraws), whole, when a skinned pipeline it needs cannot be made, the palette buffer cannot grow
// to hold its palettes after the frame's, or its new meshes cannot be put on the GPU; the first such flush is logged.
// Without the skinned shader every flush does, which Create logs once. What fails after the flush, at Present (mapping
// the palettes' transfer buffer, as the vertex arenas'), loses the frame, which is logged.
class GPU_API GpuFrameTarget final : public Frame::IFrameTarget
{
public:
    // The error names what failed to be made (a pipeline, the fonts) and why. `renderScalePercent` is [Video]
    // RenderScale: under MaxRenderScalePercent the scene before SceneCanvas::endScene is drawn at that share of the
    // area and stretched to it with FSR 1's EASU, and each area's size is logged once. `sharpnessPercent` is [Video]
    // Sharpness: above MinSharpnessPercent RCAS sharpens the scene where it ends, at any scale. `fsr` makes EASU's and
    // RCAS's pipelines when either is used; if it fails, the failure is logged and the scene is stretched with a linear
    // filter, unsharpened.
    static Core::Expected<std::unique_ptr<GpuFrameTarget>, std::string>
    Create(GpuDevice& device, GpuTextureTable& textures, Frame::RasterizerFactory fonts,
           std::function<Core::PixelSize()> screen, Core::IClock& clock, Core::Log& log,
           int renderScalePercent = MaxRenderScalePercent, int sharpnessPercent = MinSharpnessPercent,
           const GpuFsrFactory& fsr = &GpuFsr::Create, const GpuSkinningOptions& skinning = {});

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

    // The skinned meshes' corners it keeps on the GPU.
    [[nodiscard]] const GpuSkinnedMeshes& SkinnedMeshes() const;

private:
    // The buffers a replay's draws read: the vertex arenas, and the palettes of the skinned draws.
    struct VertexBindings
    {
        SDL_GPUBufferBinding sprites{};
        SDL_GPUBufferBinding models{};
        SDL_GPUBufferBinding palettes{};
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
                   Core::Log& log, std::size_t largestPaletteBytes);

    // Adds the batch to the queue and empties it, keeping its state.
    void FlushSprites();
    // Adds the 3D pass batch to the queue and empties it, keeping the same pass.
    void FlushModels();
    // m_models itself, or its expansion if it holds skinned draws that PrepareSkinning cannot put on the GPU.
    [[nodiscard]] const ModelBatch& ModelsToDraw();
    // m_models' skinned pipelines, room for its palettes after the frame's, and its skinned meshes on the GPU.
    Core::Expected<void, std::string> PrepareSkinning();
    // The pipeline of each of m_models' skinned draws.
    Core::Expected<void, std::string> MakeSkinnedPipelines();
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
    // Releases the scene's textures and RCAS's too.
    void ReleaseTargets();
    [[nodiscard]] bool HasTargets() const;
    // The scene's color and depth at the render scale of the frame's area; none at 100 %. A failure is logged and the
    // frames are drawn whole at the window's size.
    void MakeTheSceneTargets();
    void FollowTheSceneBackground();
    void ReleaseTheSceneTargets();
    [[nodiscard]] bool HasSceneTargets() const;
    // FSR 1's pipelines, when a scale under 100 % or a sharpness asks for them.
    void MakeTheFsr(const GpuFsrFactory& make);
    // RCAS's source, a color texture of the frame's area, with a sharpness and FSR; none otherwise or when making it
    // failed, which is logged, and the scene is then not sharpened.
    void MakeTheSharpeningTarget();
    // Whether the scene's end changes the frame: it is drawn smaller, or sharpened.
    [[nodiscard]] bool EndsTheScene() const;

    // Replays the queue into the command buffer, and submits it after a blit to the swapchain texture.
    void DrawToTheWindow();
    void Blit(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* swapchain, std::uint32_t width,
              std::uint32_t height) const;
    // The whole scene color onto the whole frame color, with a linear filter.
    void Stretch(SDL_GPUCommandBuffer* commands) const;
    // The scene, drawn, brought to the frame color: stretched (EASU, or Stretch without FSR) and sharpened with RCAS
    // through RCAS's texture. At the window's size only RCAS runs, from a copy of the frame color.
    void FinishTheScene(SDL_GPUCommandBuffer* commands);
    void CopyTheFrameColor(SDL_GPUCommandBuffer* commands);

    // Records the queue into the command buffer: a copy pass with its vertices, then its render passes. A frame whose
    // area was not cleared yet gets one render pass, even with nothing queued.
    Core::Expected<void, std::string> Replay(SDL_GPUCommandBuffer* commands);
    Core::Expected<VertexBindings, std::string> UploadVertices(SDL_GPUCommandBuffer* commands);
    void RecordPass(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued, const VertexBindings& vertices);
    // The scene's passes into the scene's textures (the frame's at 100 %), FinishTheScene, and the interface's passes
    // over it; below 100 % they start from a cleared depth (MuMain's rule).
    void ReplayScaled(SDL_GPUCommandBuffer* commands, const VertexBindings& vertices, std::size_t sceneEnd);
    // Each pass into `target`, the first as `target` says and the rest loading; none queued records one empty pass.
    void RecordPasses(SDL_GPUCommandBuffer* commands, std::span<const GpuQueuedPass> passes,
                      const VertexBindings& vertices, PassTarget target);
    // False, after logging, when the pass cannot begin.
    bool RecordPassInto(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued, const VertexBindings& vertices,
                        const PassTarget& target);
    void RecordDraw(const GpuQueuedDraw& draw, PassState& state);
    // Binds the draw's vertices (and a skinned draw's palettes); false, binding nothing, when they are not there.
    bool BindVertices(const GpuQueuedDraw& draw, PassState& state) const;
    void PushDrawUniforms(const GpuQueuedDraw& draw, PassState& state) const;
    // Null after logging, once per key, that the pipeline could not be made.
    [[nodiscard]] SDL_GPUGraphicsPipeline* PipelineOf(const GpuQueuedDraw& draw);

    // ReadBack's command buffer: the replay, which empties the queue, and the download of the `screen` rectangle into
    // `download`, rows `pitch` bytes apart; waited for.
    Core::Expected<void, std::string> ReplayAndDownload(SDL_GPUTransferBuffer* download, Core::PixelSize screen,
                                                        std::uint32_t pitch);

    GpuDevice& m_device;
    GpuTextureTable& m_textures;
    GpuPipelines m_pipelines;
    // FSR 1's passes; none when nothing uses them or making them failed.
    std::optional<GpuFsr> m_fsr;
    SDL_GPUTextureFormat m_depthFormat;
    std::function<Core::PixelSize()> m_screen;
    Core::IClock& m_clock;
    Core::Log& m_log;
    int m_renderScale = MaxRenderScalePercent;
    int m_sharpness = MinSharpnessPercent;
    GpuVertexRing m_spriteVertices;
    GpuVertexRing m_modelVertices;
    GpuVertexRing m_paletteRows;
    GpuSkinnedMeshes m_skinnedMeshes;
    // The frames begun so far, which tell GpuSkinnedMeshes when a mesh was last drawn.
    std::uint64_t m_frame = 0;
    // Whether a flush already had to expand its skinned draws on the CPU, which is logged once.
    bool m_expandedOnTheCpu = false;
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
    // RCAS's source, of m_area: EASU's target below 100 %, a copy of m_color at 100 %.
    SDL_GPUTexture* m_upscaled = nullptr;
    GpuFrameQueue m_queue;
    GpuTextureLookup m_spriteLookup;
    GpuTextureLookup m_modelLookup;
    GpuSkinnedMeshLookup m_meshLookup;
    std::set<std::uint16_t> m_warnedSpriteSlots;
    std::set<std::uint16_t> m_warnedModelSlots;
    std::vector<std::pair<GpuDrawKind, ModelPipelineKey>> m_failedModelPipelines;
    SpriteBatch m_sprites;
    ModelBatch m_models;
    // m_models with its skinned draws expanded into triangles, reused from frame to frame.
    ModelBatch m_expandedModels;
    // After the batch, which its drawer holds.
    std::unique_ptr<Frame::SceneText> m_text;
    Frame::EmptyWorldView m_world;
    std::optional<Frame::SceneCanvas> m_canvas;
    Frame::FrameCounts m_counts;
};
} // namespace Client::Render::Gpu
