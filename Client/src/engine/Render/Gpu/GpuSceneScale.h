#pragma once

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuPassRecorder.h"
#include "Render/RenderScale.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <optional>

// The render scale's and the sharpness's part of a frame target ([Video] RenderScale and Sharpness).
namespace Client::Render::Gpu
{
class GpuDevice;

// [Video] RenderScale and Sharpness, and what makes FSR 1's pipelines.
struct GpuSceneScaleOptions
{
    int renderScalePercent = MaxRenderScalePercent;
    int sharpnessPercent = MinSharpnessPercent;
    GpuFsrFactory fsr = &GpuFsr::Create;
};

// The scene's color and depth at the render scale of the frame's area (none at 100 %), FSR 1's pipelines, and RCAS's
// source texture; and how the drawn scene reaches the frame's color: stretched (EASU, or a linear blit without FSR)
// and sharpened with RCAS.
class GpuSceneScale
{
public:
    // The device and the log outlive it. FSR's pipelines are made with the options' factory the first time the render
    // scale is under MaxRenderScalePercent or the sharpness above MinSharpnessPercent, here or in Choose; a failure is
    // logged once, and the scene is then stretched with a linear filter, unsharpened.
    GpuSceneScale(GpuDevice& device, SDL_GPUTextureFormat depthFormat, Core::Log& log,
                  const GpuSceneScaleOptions& options);
    GpuSceneScale(const GpuSceneScale&) = delete;
    GpuSceneScale& operator=(const GpuSceneScale&) = delete;
    GpuSceneScale(GpuSceneScale&&) = delete;
    GpuSceneScale& operator=(GpuSceneScale&&) = delete;
    ~GpuSceneScale();

    // The scene's textures for the frame's `area`, and RCAS's source of `area`, made to clear to `background`. A
    // failure is logged: without the scene's textures the frame is drawn whole at the window's size, without RCAS's
    // source the scene is not sharpened.
    void Follow(Core::PixelSize area, const glm::vec3& background);
    // Makes the scene's color again when the background changed (D3D12 wants the texture's clear value to match).
    void FollowTheBackground(const glm::vec3& background);
    void Release();
    // Another render scale and sharpness while running: the textures are made again for `area` (none for a 0 × 0
    // one, which Follow makes later), as Follow makes them.
    void Choose(int renderScalePercent, int sharpnessPercent, Core::PixelSize area, const glm::vec3& background);

    // Whether the scene is drawn smaller than the frame: its textures are there.
    [[nodiscard]] bool IsSmaller() const;
    // Whether the scene's end changes the frame: it is drawn smaller, or sharpened.
    [[nodiscard]] bool EndsTheScene() const;
    // The scene's textures, cleared; only when IsSmaller.
    [[nodiscard]] GpuPassTarget SceneTarget() const;

    // The scene, drawn, brought to `frame`, the frame's color of `area`: stretched (EASU, or a linear blit without FSR)
    // and sharpened with RCAS through RCAS's texture. At the window's size only RCAS runs, from a copy of `frame`.
    void Finish(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* frame, Core::PixelSize area);

private:
    void MakeTheFsrOnce();
    void MakeTheSceneTargets(Core::PixelSize area, const glm::vec3& background);
    void MakeTheSharpeningTarget(Core::PixelSize area, const glm::vec3& background);
    void ReleaseTheSceneTargets();
    // The whole scene color onto the whole frame color, with a linear filter.
    void Stretch(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* frame, Core::PixelSize area) const;
    void CopyTheFrameColor(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* frame, Core::PixelSize area);

    GpuDevice& m_device;
    SDL_GPUTextureFormat m_depthFormat;
    Core::Log& m_log;
    int m_renderScale;
    int m_sharpness;
    GpuFsrFactory m_makeFsr;
    // Whether making FSR's passes was tried: a failure is not tried again.
    bool m_fsrTried = false;
    // FSR 1's passes; none until something uses them, or when making them failed.
    std::optional<GpuFsr> m_fsr;
    // ScaledSize of the frame's area at m_renderScale; null textures at 100 %, for a 0 × 0 area, or when making them
    // failed.
    Core::PixelSize m_sceneArea{};
    SDL_GPUTexture* m_sceneColor = nullptr;
    SDL_GPUTexture* m_sceneDepth = nullptr;
    glm::vec3 m_sceneBackground{0.0f, 0.0f, 0.0f};
    // RCAS's source, of the frame's area: EASU's target below 100 %, a copy of the frame's color at 100 %.
    SDL_GPUTexture* m_upscaled = nullptr;
};
} // namespace Client::Render::Gpu
