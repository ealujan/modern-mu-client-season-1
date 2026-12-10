#pragma once

#include "Core/Expected.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Render::Gpu
{
class GpuDevice;

// What a model draw's pipeline holds of GlModelRenderer's state: the blend (Opaque and Shadow blend the same, as do
// Alpha and BlendedShadow), the culling, and depth's test and write. The rest goes in uniforms.
struct ModelPipelineKey
{
    ModelBlend blend = ModelBlend::Opaque;
    bool cull = true;
    bool depthTest = true;
    bool depthWrite = true;
};

// The four shaders of GpuShaderBlobs.h and the pipelines built from them: three for the 2D (one per BlendMode), and up
// to 48 for the 3D, built the first time a draw asks for each.
class GpuPipelines
{
public:
    [[nodiscard]] static Core::Expected<GpuPipelines, std::string>
    Create(const GpuDevice& device, SDL_GPUTextureFormat colorFormat, SDL_GPUTextureFormat depthFormat);
    GpuPipelines(const GpuPipelines&) = delete;
    GpuPipelines& operator=(const GpuPipelines&) = delete;
    GpuPipelines(GpuPipelines&& other) noexcept;
    GpuPipelines& operator=(GpuPipelines&&) = delete;
    ~GpuPipelines();

    [[nodiscard]] SDL_GPUGraphicsPipeline* Sprite(BlendMode blend) const;
    [[nodiscard]] SDL_GPUGraphicsPipeline* Model(const ModelPipelineKey& key);
    [[nodiscard]] std::size_t ModelPipelinesBuilt() const;

private:
    static constexpr std::size_t ModelBlendKinds = 6;
    static constexpr std::size_t ModelPipelineCount = ModelBlendKinds * 8;

    GpuPipelines(SDL_GPUDevice* device, SDL_GPUTextureFormat colorFormat, SDL_GPUTextureFormat depthFormat);

    SDL_GPUDevice* m_device;
    SDL_GPUTextureFormat m_colorFormat;
    SDL_GPUTextureFormat m_depthFormat;
    SDL_GPUShader* m_spriteVertex = nullptr;
    SDL_GPUShader* m_spriteFragment = nullptr;
    SDL_GPUShader* m_modelVertex = nullptr;
    SDL_GPUShader* m_modelFragment = nullptr;
    std::array<SDL_GPUGraphicsPipeline*, 3> m_sprites{};
    std::array<SDL_GPUGraphicsPipeline*, ModelPipelineCount> m_models{};
};
} // namespace Client::Render::Gpu
