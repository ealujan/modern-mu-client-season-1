#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "GpuApi.h"

#include <SDL3/SDL_gpu.h>

#include <functional>
#include <string>

// FSR 1 on SDL GPU (AMD's FidelityFX Super Resolution 1.0, Shaders/FsrCommon.hlsli): EASU upscales the scene drawn at
// the render scale to the window's size, and RCAS sharpens it. Each pass is one triangle over its whole target, in a
// render pass of its own, with no depth and no blending.
namespace Client::Render::Gpu
{
class GpuDevice;

// A color texture and its size in pixels: an FSR pass's source or target, read or drawn whole.
struct GpuFsrImage
{
    SDL_GPUTexture* texture = nullptr;
    Core::PixelSize size{};
};

// The two passes' pipelines and samplers (linear for EASU's gathers, nearest for RCAS's loads, both clamped to the
// edge). The device outlives it.
class GPU_API GpuFsr
{
public:
    // The pipelines draw into color targets of `color`'s format. The error names what failed and SDL's reason.
    [[nodiscard]] static Core::Expected<GpuFsr, std::string> Create(const GpuDevice& device,
                                                                    SDL_GPUTextureFormat color);
    GpuFsr(const GpuFsr&) = delete;
    GpuFsr& operator=(const GpuFsr&) = delete;
    GpuFsr(GpuFsr&& other) noexcept;
    GpuFsr& operator=(GpuFsr&&) = delete;
    ~GpuFsr();

    // EASU from `source` onto `target`, larger. The error names the pass and SDL's reason.
    Core::Expected<void, std::string> Upscale(SDL_GPUCommandBuffer* commands, GpuFsrImage source,
                                              GpuFsrImage target) const;
    // RCAS from `source` onto `target`, of its size, `stops` under its strongest sharpening (RcasStops).
    Core::Expected<void, std::string> Sharpen(SDL_GPUCommandBuffer* commands, GpuFsrImage source, GpuFsrImage target,
                                              float stops) const;

private:
    explicit GpuFsr(SDL_GPUDevice* device);
    void Release();

    SDL_GPUDevice* m_device;
    SDL_GPUGraphicsPipeline* m_easu = nullptr;
    SDL_GPUGraphicsPipeline* m_rcas = nullptr;
    SDL_GPUSampler* m_linear = nullptr;
    SDL_GPUSampler* m_nearest = nullptr;
};

// How a frame target makes its GpuFsr: GpuFsr::Create, or a test's.
using GpuFsrFactory = std::function<Core::Expected<GpuFsr, std::string>(const GpuDevice&, SDL_GPUTextureFormat)>;
} // namespace Client::Render::Gpu
