#include "Render/Gpu/GpuSceneScale.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFrameTextures.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuPassRecorder.h"
#include "Render/RenderScale.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <utility>

namespace Client::Render::Gpu
{
GpuSceneScale::GpuSceneScale(GpuDevice& device, SDL_GPUTextureFormat depthFormat, Core::Log& log,
                             const GpuSceneScaleOptions& options)
    : m_device(device), m_depthFormat(depthFormat), m_log(log), m_renderScale(options.renderScalePercent),
      m_sharpness(options.sharpnessPercent), m_makeFsr(options.fsr)
{
    MakeTheFsrOnce();
}

void GpuSceneScale::MakeTheFsrOnce()
{
    if (m_fsrTried || (m_renderScale >= MaxRenderScalePercent && m_sharpness <= MinSharpnessPercent))
    {
        return;
    }
    m_fsrTried = true;
    auto made = m_makeFsr(m_device, ColorFormat);
    if (!made.HasValue())
    {
        m_log.Error("no se pudo armar FSR 1: {}; la escena se estira con un filtro lineal, sin afilar", made.Error());
        return;
    }
    m_fsr.emplace(std::move(made).Value());
}

void GpuSceneScale::Choose(int renderScalePercent, int sharpnessPercent, Core::PixelSize area,
                           const glm::vec3& background)
{
    if (renderScalePercent == m_renderScale && sharpnessPercent == m_sharpness)
    {
        return;
    }
    m_renderScale = renderScalePercent;
    m_sharpness = sharpnessPercent;
    MakeTheFsrOnce();
    Release();
    if (area.width > 0 && area.height > 0)
    {
        Follow(area, background);
    }
}

GpuSceneScale::~GpuSceneScale()
{
    Release();
}

void GpuSceneScale::Follow(Core::PixelSize area, const glm::vec3& background)
{
    MakeTheSceneTargets(area, background);
    MakeTheSharpeningTarget(area, background);
}

void GpuSceneScale::MakeTheSceneTargets(Core::PixelSize area, const glm::vec3& background)
{
    if (m_renderScale >= MaxRenderScalePercent)
    {
        return;
    }
    m_sceneArea = ScaledSize(area, m_renderScale);
    SDL_GPUDevice* gpu = m_device.Device();
    m_sceneColor = CreateColorTarget(gpu, m_sceneArea, background);
    m_sceneBackground = background;
    m_sceneDepth = CreateDepthTarget(gpu, m_sceneArea, m_depthFormat);
    if (!IsSmaller())
    {
        m_log.Error("no se pudo crear la escena de {} × {} en SDL GPU: {}; el 3D se dibuja al 100 %", m_sceneArea.width,
                    m_sceneArea.height, SDL_GetError());
        ReleaseTheSceneTargets();
        return;
    }
    m_log.Info("escala de render: {} % ({} × {} de {} × {})", m_renderScale, m_sceneArea.width, m_sceneArea.height,
               area.width, area.height);
}

void GpuSceneScale::MakeTheSharpeningTarget(Core::PixelSize area, const glm::vec3& background)
{
    if (!m_fsr.has_value() || m_sharpness <= MinSharpnessPercent)
    {
        return;
    }
    // Never cleared: EASU or the copy fills it whole.
    m_upscaled = CreateColorTarget(m_device.Device(), area, background);
    if (m_upscaled == nullptr)
    {
        m_log.Error("no se pudo crear la textura de RCAS de {} × {} en SDL GPU: {}; la escena no se afila", area.width,
                    area.height, SDL_GetError());
    }
}

void GpuSceneScale::FollowTheBackground(const glm::vec3& background)
{
    if (m_sceneColor == nullptr || m_sceneBackground == background)
    {
        return;
    }
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_ReleaseGPUTexture(gpu, std::exchange(m_sceneColor, nullptr));
    m_sceneColor = CreateColorTarget(gpu, m_sceneArea, background);
    m_sceneBackground = background;
    if (m_sceneColor == nullptr)
    {
        m_log.Error("no se pudo recrear la escena con el fondo nuevo en SDL GPU: {}; el 3D se dibuja al 100 %",
                    SDL_GetError());
        ReleaseTheSceneTargets();
    }
}

void GpuSceneScale::Release()
{
    ReleaseTheSceneTargets();
    if (m_upscaled != nullptr)
    {
        SDL_ReleaseGPUTexture(m_device.Device(), std::exchange(m_upscaled, nullptr));
    }
}

void GpuSceneScale::ReleaseTheSceneTargets()
{
    SDL_GPUDevice* gpu = m_device.Device();
    if (m_sceneColor != nullptr)
    {
        SDL_ReleaseGPUTexture(gpu, std::exchange(m_sceneColor, nullptr));
    }
    if (m_sceneDepth != nullptr)
    {
        SDL_ReleaseGPUTexture(gpu, std::exchange(m_sceneDepth, nullptr));
    }
}

bool GpuSceneScale::IsSmaller() const
{
    return m_sceneColor != nullptr && m_sceneDepth != nullptr;
}

bool GpuSceneScale::EndsTheScene() const
{
    return IsSmaller() || m_upscaled != nullptr;
}

GpuPassTarget GpuSceneScale::SceneTarget() const
{
    return GpuPassTarget{.color = m_sceneColor, .depth = m_sceneDepth, .area = m_sceneArea, .clearDepth = true};
}

void GpuSceneScale::Finish(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* frame, Core::PixelSize area)
{
    if (!m_fsr.has_value())
    {
        Stretch(commands, frame, area);
        return;
    }
    const GpuFsrImage frameImage{.texture = frame, .size = area};
    const GpuFsrImage upscaled{.texture = m_upscaled, .size = area};
    const bool sharpens = m_upscaled != nullptr;
    if (IsSmaller())
    {
        const auto easu = m_fsr->Upscale(commands, GpuFsrImage{.texture = m_sceneColor, .size = m_sceneArea},
                                         sharpens ? upscaled : frameImage);
        if (!easu.HasValue())
            m_log.Error("{}", easu.Error());
    }
    else
    {
        CopyTheFrameColor(commands, frame, area);
    }
    if (sharpens)
    {
        const auto rcas = m_fsr->Sharpen(commands, upscaled, frameImage, RcasStops(m_sharpness));
        if (!rcas.HasValue())
            m_log.Error("{}", rcas.Error());
    }
}

void GpuSceneScale::Stretch(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* frame, Core::PixelSize area) const
{
    SDL_GPUBlitInfo blit{};
    blit.source.texture = m_sceneColor;
    blit.source.w = static_cast<std::uint32_t>(m_sceneArea.width);
    blit.source.h = static_cast<std::uint32_t>(m_sceneArea.height);
    blit.destination.texture = frame;
    blit.destination.w = static_cast<std::uint32_t>(area.width);
    blit.destination.h = static_cast<std::uint32_t>(area.height);
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(commands, &blit);
}

void GpuSceneScale::CopyTheFrameColor(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* frame, Core::PixelSize area)
{
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    if (copy == nullptr)
    {
        m_log.Error("{}", SdlFailure("empezar la copia del color para RCAS"));
        return;
    }
    SDL_GPUTextureLocation source{};
    source.texture = frame;
    SDL_GPUTextureLocation destination{};
    destination.texture = m_upscaled;
    SDL_CopyGPUTextureToTexture(copy, &source, &destination, static_cast<std::uint32_t>(area.width),
                                static_cast<std::uint32_t>(area.height), 1, false);
    SDL_EndGPUCopyPass(copy);
}
} // namespace Client::Render::Gpu
