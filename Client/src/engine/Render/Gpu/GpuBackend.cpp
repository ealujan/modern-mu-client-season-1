#include "Render/Gpu/GpuBackend.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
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
#include "Render/SceneEffects.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
// Alpha of the color PresentColor clears to.
constexpr float OpaqueAlpha = 1.0f;

// Log text for a failed SDL call: what was being done, and SDL's reason.
std::string SdlFailure(const char* what)
{
    return std::format("GpuBackend: {}: {}", what, SDL_GetError());
}

// Clears the swapchain texture to the color, in a render pass of its own.
void ClearTo(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target, const glm::vec3& color)
{
    SDL_GPUColorTargetInfo info{};
    info.texture = target;
    info.clear_color = SDL_FColor{color.r, color.g, color.b, OpaqueAlpha};
    info.load_op = SDL_GPU_LOADOP_CLEAR;
    info.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &info, 1, nullptr);
    SDL_EndGPURenderPass(pass);
}
} // namespace

std::vector<std::uint8_t> GpuBackend::NoScreenReader::ReadTheScreen(Core::PixelSize /*screen*/)
{
    return {};
}

Core::Expected<std::unique_ptr<GpuBackend>, std::string>
GpuBackend::Create(SDL_Window* window, const GpuDeviceOptions& options, std::function<Core::PixelSize()> pixelSize,
                   Core::IClock& clock, Core::Log& log, int renderScalePercent, int sharpnessPercent)
{
    auto device = GpuDevice::Create(window, options);
    if (!device.HasValue())
    {
        return Core::Unexpected<std::string>(device.Error());
    }
    auto textures = GpuTextureTable::Create(*device.Value());
    if (!textures.HasValue())
    {
        return Core::Unexpected<std::string>(textures.Error());
    }
    std::unique_ptr<GpuBackend> backend(
        new GpuBackend(std::move(device).Value(), std::move(textures).Value(), std::move(pixelSize), clock, log));
    backend->m_renderScale = renderScalePercent;
    backend->m_sharpness = sharpnessPercent;
    return backend;
}

GpuBackend::GpuBackend(std::unique_ptr<GpuDevice> device, std::unique_ptr<GpuTextureTable> textures,
                       std::function<Core::PixelSize()> pixelSize, Core::IClock& clock, Core::Log& log)
    : m_pixelSize(std::move(pixelSize)), m_clock(clock), m_log(log), m_device(std::move(device)),
      m_textures(std::move(textures))
{
}

GpuBackend::~GpuBackend() = default;

std::vector<std::string> GpuBackend::Describe() const
{
    std::vector<std::string> lines{std::format("SDL GPU: {}", m_device->Driver())};
    const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(m_device->Device());
    const char* name = SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr);
    if (name != nullptr)
    {
        lines.push_back(std::format("GPU: {}", name));
    }
    return lines;
}

Platform::VSyncMode GpuBackend::VSync() const
{
    return m_device->VSync();
}

const std::string& GpuBackend::VSyncNote() const
{
    return m_device->VSyncNote();
}

void GpuBackend::SetVSync(Platform::VSyncMode vsync)
{
    m_device->SetVSync(vsync);
}

void GpuBackend::SetSceneScale(int renderScalePercent, int sharpnessPercent)
{
    m_renderScale = renderScalePercent;
    m_sharpness = sharpnessPercent;
    if (m_frame)
    {
        m_frame->SetSceneScale(renderScalePercent, sharpnessPercent);
    }
}

void GpuBackend::SetSceneEffects(const SceneEffects& effects)
{
    m_effects = effects;
    if (m_frame)
    {
        m_frame->SetSceneEffects(effects);
    }
}

bool GpuBackend::DrawsSceneEffects() const
{
    return true;
}

void GpuBackend::Resize(Core::PixelSize /*size*/)
{
    // The frame's textures follow the pixelSize that Create got, on every frame; the swapchain follows the window.
}

void GpuBackend::PresentColor(const glm::vec3& color)
{
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(m_device->Device());
    if (commands == nullptr)
    {
        m_log.Error("{}", SdlFailure("no se pudo pedir un command buffer"));
        return;
    }
    SDL_GPUTexture* swapchain = nullptr;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, m_device->Window(), &swapchain, nullptr, nullptr))
    {
        m_log.Error("{}", SdlFailure("no se pudo tomar la textura de la ventana"));
        SDL_CancelGPUCommandBuffer(commands);
        return;
    }
    if (swapchain != nullptr)
    {
        ClearTo(commands, swapchain, color);
    }
    if (!SDL_SubmitGPUCommandBuffer(commands))
    {
        m_log.Error("{}", SdlFailure("no se pudo enviar el command buffer"));
    }
}

ITextureStore& GpuBackend::Textures()
{
    return *m_textures;
}

Frame::IScreenReader& GpuBackend::ScreenReader()
{
    if (m_screenReader)
    {
        return *m_screenReader;
    }
    return m_noScreenReader;
}

Core::Expected<FrameDevices, std::string> GpuBackend::OpenFrames(Frame::RasterizerFactory fonts)
{
    if (!m_frame)
    {
        auto created = GpuFrameTarget::Create(*m_device, *m_textures, std::move(fonts), m_pixelSize, m_clock, m_log,
                                              m_renderScale, m_sharpness);
        if (!created.HasValue())
        {
            return Core::Unexpected<std::string>(created.Error());
        }
        m_frame = std::move(created).Value();
        m_frame->SetSceneEffects(m_effects);
        m_screenReader = std::make_unique<GpuScreenReader>(*m_frame, m_log);
    }
    return FrameDevices{.frame = *m_frame, .textMeasure = m_frame->TextMeasure()};
}

Frame::FrameCounts GpuBackend::TakeCounts()
{
    return m_frame ? m_frame->TakeCounts() : Frame::FrameCounts{};
}

std::optional<std::string> GpuBackend::Failure() const
{
    return m_frame ? m_frame->Failure() : std::nullopt;
}
} // namespace Client::Render::Gpu
