#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "GpuApi.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuPassRecorder.h"
#include "Render/SceneEffects.h"
#include "Render/SceneLamp.h"
#include "Render/SceneMood.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Client::Render::Gpu
{
class GpuDevice;

// The scene's passes of a frame and what they read.
struct GpuSceneFrame
{
    std::span<const GpuQueuedPass> passes;
    GpuVertexBindings vertices;
    std::span<const SceneLamp> lamps;
    SceneMood mood;
    glm::vec3 background{};
};

// Draws a frame's scene with its effects: the depth of its solids and the sun's shadow map, the contact between them,
// the scene itself in half floats, the glow of what adds light, and the finish into the frame's color.
class GPU_API GpuSceneEffects
{
public:
    // The error names what could not be made. All of them outlive it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuSceneEffects>, std::string>
    Create(GpuDevice& device, const GpuTextureTable& textures, const GpuSkinnedMeshes& meshes, Core::Log& log);

    GpuSceneEffects(const GpuSceneEffects&) = delete;
    GpuSceneEffects& operator=(const GpuSceneEffects&) = delete;
    GpuSceneEffects(GpuSceneEffects&&) = delete;
    GpuSceneEffects& operator=(GpuSceneEffects&&) = delete;
    ~GpuSceneEffects();

    // The scene into `frame`, the frame's color of `area`. False when it could not, and nothing was drawn.
    bool Draw(SDL_GPUCommandBuffer* commands, const GpuSceneFrame& scene, const SceneEffects& effects,
              SDL_GPUTexture* frame, Core::PixelSize area);

private:
    static constexpr std::size_t GlowSteps = 6;

    struct Pipelines;
    struct View;

    GpuSceneEffects(GpuDevice& device, Core::Log& log);
    [[nodiscard]] Core::Expected<void, std::string> CreateFullscreenPipelines();
    // The textures of `area`; false when one could not be made.
    bool Follow(Core::PixelSize area);
    void ReleaseTargets();
    void RecordDepth(SDL_GPUCommandBuffer* commands, const GpuSceneFrame& scene, const View& view);
    void RecordContact(SDL_GPUCommandBuffer* commands, const View& view);
    void RecordScene(SDL_GPUCommandBuffer* commands, const GpuSceneFrame& scene, const SceneEffects& effects,
                     const View& view);
    void RecordGlow(SDL_GPUCommandBuffer* commands);
    void RecordFinish(SDL_GPUCommandBuffer* commands, const SceneMood& mood, const SceneEffects& effects,
                      const View& view, SDL_GPUTexture* frame);
    void Fullscreen(SDL_GPUCommandBuffer* commands, std::string_view name, SDL_GPUGraphicsPipeline* pipeline,
                    std::span<const SDL_GPUTextureSamplerBinding> images, std::span<const std::byte> constants,
                    SDL_GPUTexture* target, bool adds = false);

    GpuDevice& m_device;
    Core::Log& m_log;
    std::unique_ptr<Pipelines> m_pipelines;
    Core::PixelSize m_area{};
    SDL_GPUTexture* m_sunDepth = nullptr;
    SDL_GPUTexture* m_depth = nullptr;
    SDL_GPUTexture* m_contact = nullptr;
    SDL_GPUTexture* m_contactSmooth = nullptr;
    // The scene at one sample, which the rest reads, and at four, which goes into it.
    SDL_GPUTexture* m_color = nullptr;
    SDL_GPUTexture* m_plainDepth = nullptr;
    SDL_GPUTexture* m_manyColor = nullptr;
    SDL_GPUTexture* m_manyDepth = nullptr;
    std::array<SDL_GPUTexture*, GlowSteps> m_glow{};
};
} // namespace Client::Render::Gpu
