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
#include "Render/Gpu/GpuFrameFailures.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuPassRecorder.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuGuiRenderer.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuSceneEffects.h"
#include "Render/Gpu/GpuSceneScale.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuVertexRing.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/RenderScale.h"
#include "Render/SceneEffects.h"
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
    // Another render scale and sharpness than Create's, from the next BeginFrame: a frame already begun keeps the ones
    // it began with.
    void SetSceneScale(int renderScalePercent, int sharpnessPercent);
    // The scene's effects from the next frame on; without any, the plain picture, and what they need is given back.
    void SetSceneEffects(const SceneEffects& effects);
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

    // GpuFrameFailures::Lost of the frames presented so far.
    [[nodiscard]] std::optional<std::string> Failure() const;

private:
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
                   Core::Log& log, std::size_t largestPaletteBytes, const GpuSceneScaleOptions& scale);

    // Adds the batch to the queue and empties it, keeping its state.
    void FlushSprites();
    // Adds the 3D pass batch to the queue and empties it, keeping the same pass.
    void FlushModels();
    // Queues the GUI's commands at the window's size, over what was queued before them, and clears them (the meshes
    // stay).
    void FlushGui();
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

    // Makes the color and depth textures again when the area changed, or when making them failed for the last frame. A
    // failure fails the frame (GpuFrameFailures), which draws nothing.
    void FollowTheDrawingArea(Core::PixelSize area);
    void FollowTheBackground();
    // SetSceneScale's choice, if any, into the scene's textures.
    void FollowTheSceneScale();
    // Releases the scene's textures and RCAS's too.
    void ReleaseTargets();
    [[nodiscard]] bool HasTargets() const;

    // Sends the table's waiting texture copies, replays the queue into the frame's command buffer, and submits it after
    // a blit to the swapchain texture. Each step that fails fails the frame; a frame with no swapchain texture (a
    // minimized window) is skipped.
    void DrawToTheWindow();
    void Blit(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* swapchain, std::uint32_t width,
              std::uint32_t height) const;

    // Records the queue into the command buffer: a copy pass with its vertices, then its render passes. A frame whose
    // area was not cleared yet gets one render pass, even with nothing queued.
    Core::Expected<void, std::string> Replay(SDL_GPUCommandBuffer* commands);
    Core::Expected<GpuVertexBindings, std::string> UploadVertices(SDL_GPUCommandBuffer* commands);
    void RecordPass(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued, const GpuVertexBindings& vertices);
    // The scene's passes into the scene's textures (the frame's at 100 %), GpuSceneScale::Finish, and the interface's
    // passes over it; below 100 % they start from a cleared depth (MuMain's rule).
    void ReplayScaled(SDL_GPUCommandBuffer* commands, const GpuVertexBindings& vertices, std::size_t sceneEnd);
    // The scene with its effects into the frame's color; false when there are none, or they could not draw it.
    bool DrawTheEffects(SDL_GPUCommandBuffer* commands, const GpuVertexBindings& vertices, std::size_t sceneEnd);
    // Each pass into `target`, the first as `target` says and the rest loading; none queued records one empty pass.
    void RecordPasses(SDL_GPUCommandBuffer* commands, std::span<const GpuQueuedPass> passes,
                      const GpuVertexBindings& vertices, GpuPassTarget target);

    // ReadBack's command buffer, after the table's waiting texture copies: the replay, which empties the queue, and the
    // download of the `screen` rectangle into `download`, rows `pitch` bytes apart; waited for.
    Core::Expected<void, std::string> ReplayAndDownload(SDL_GPUTransferBuffer* download, Core::PixelSize screen,
                                                        std::uint32_t pitch);

    GpuDevice& m_device;
    GpuTextureTable& m_textures;
    GpuPipelines m_pipelines;
    SDL_GPUTextureFormat m_depthFormat;
    std::function<Core::PixelSize()> m_screen;
    Core::IClock& m_clock;
    Core::Log& m_log;
    GpuFrameFailures m_failures;
    GpuVertexRing m_spriteVertices;
    GpuVertexRing m_modelVertices;
    GpuVertexRing m_guiVertices;
    GpuVertexRing m_paletteRows;
    GpuSkinnedMeshes m_skinnedMeshes;
    // After the pipelines and the meshes, which it reads.
    GpuPassRecorder m_recorder;
    GpuSceneScale m_scale;
    SceneEffects m_chosenEffects;
    // Made when an effect is chosen; null without any, and when it could not be made.
    std::unique_ptr<GpuSceneEffects> m_effects;
    // What SetSceneScale chose since the last frame began; its factory is not used.
    std::optional<GpuSceneScaleOptions> m_chosenScale;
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
    SceneState m_sceneState = SceneState::Open;
    GpuFrameQueue m_queue;
    GpuTextureLookup m_spriteLookup;
    GpuTextureLookup m_modelLookup;
    GpuGuiRenderer m_guiRenderer;
    GpuSkinnedMeshLookup m_meshLookup;
    std::set<std::uint16_t> m_warnedSpriteSlots;
    std::set<std::uint16_t> m_warnedModelSlots;
    SpriteBatch m_sprites;
    ModelBatch m_models;
    GuiDrawList m_gui;
    // m_models with its skinned draws expanded into triangles, reused from frame to frame.
    ModelBatch m_expandedModels;
    // After the batch, which its drawer holds.
    std::unique_ptr<Frame::SceneText> m_text;
    Frame::EmptyWorldView m_world;
    std::optional<Frame::SceneCanvas> m_canvas;
    Frame::FrameCounts m_counts;
};
} // namespace Client::Render::Gpu
