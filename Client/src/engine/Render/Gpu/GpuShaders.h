#pragma once

#include "Core/Expected.h"
#include "GpuApi.h"
#include "Render/Gpu/GpuDevice.h"

#include <SDL3/SDL_gpu.h>

#include <cstdint>
#include <string>

// The programs of the GPU backend: Render/Gl/Shaders.h in HLSL (the 2D's, the GUI's and the 3D's), the skinned models'
// vertex program and FSR 1's (Render/Gpu/Shaders/), compiled to SPIR-V and DXIL at the build's request
// (tools/shaders/compile_gpu_shaders.py) and kept as bytes in GpuShaderBlobs.h.
namespace Client::Render::Gpu
{
enum class GpuProgram : std::uint8_t
{
    SpriteVertex,
    SpriteFragment,
    GuiVertex,
    GuiFragment,
    ModelVertex,
    ModelFragment,
    SkinnedModelVertex,
    // FSR 1's: a triangle over the whole target, then EASU or RCAS on each of its pixels.
    FullscreenVertex,
    FsrEasuFragment,
    FsrRcasFragment,
    // The scene's effects (GpuSceneEffects): the model with them, the depth alone, and their full-screen passes.
    SceneModelFragment,
    SolidDepthFragment,
    ContactFragment,
    ContactBlurFragment,
    GlowDownFragment,
    GlowUpFragment,
    SceneFinishFragment,
};

// A bool of a constant buffer, which HLSL reads as an int.
[[nodiscard]] constexpr std::int32_t Flag(bool value)
{
    return value ? 1 : 0;
}

// One SDL_GPUShader, released with the device it was made on, which therefore outlives it.
class GPU_API GpuShader
{
public:
    GpuShader(SDL_GPUDevice* device, SDL_GPUShader* shader);
    GpuShader(const GpuShader&) = delete;
    GpuShader& operator=(const GpuShader&) = delete;
    GpuShader(GpuShader&& other) noexcept;
    GpuShader& operator=(GpuShader&& other) noexcept;
    ~GpuShader();

    [[nodiscard]] SDL_GPUShader* Get() const;

private:
    void Release();

    SDL_GPUDevice* m_device;
    SDL_GPUShader* m_shader;
};

// The program's blob in the device's shader format: entry point main, one uniform buffer (none for FullscreenVertex),
// and for a fragment program one sampler (the texture and its sampler are one binding); the skinned models' vertex
// program has two uniform buffers (the model's and the draw's) and one storage buffer (the palettes). The error names
// the program and SDL's reason.
[[nodiscard]] GPU_API Core::Expected<GpuShader, std::string> CreateGpuShader(const GpuDevice& device,
                                                                             GpuProgram program);
} // namespace Client::Render::Gpu
