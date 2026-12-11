#pragma once

#include "Core/Expected.h"
#include "GpuApi.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <string>

namespace Client::Render::Gpu
{
// What a model draw's pipeline holds of GlModelRenderer's state: the blend, the culling and the depth test and write.
// The rest goes in uniforms. With the depth test off nothing is written either, as in GL.
struct ModelPipelineKey
{
    ModelBlend blend = ModelBlend::Opaque;
    bool cull = true;
    bool depthTest = true;
    bool depthWrite = true;

    friend bool operator==(const ModelPipelineKey&, const ModelPipelineKey&) = default;
};

// The shaders and the pipelines made from them, for a frame whose color and depth targets have the given formats: one
// per BlendMode for the 2D, made at Create, and two per ModelPipelineKey for the 3D, the model's and the skinned
// model's (SkinnedModel.vert.hlsl with the model's fragment shader), each made the first time a draw asks for it. The
// sprite pipelines draw in the model's render pass, so they declare the depth target and ignore it.
class GPU_API GpuPipelines
{
public:
    // The error names the pipeline that failed (the sprite's blend) and SDL's reason.
    [[nodiscard]] static Core::Expected<GpuPipelines, std::string>
    Create(const GpuDevice& device, SDL_GPUTextureFormat color, SDL_GPUTextureFormat depth);
    GpuPipelines(const GpuPipelines&) = delete;
    GpuPipelines& operator=(const GpuPipelines&) = delete;
    GpuPipelines(GpuPipelines&& other) noexcept;
    GpuPipelines& operator=(GpuPipelines&&) = delete;
    // Releases the pipelines, then the shaders; the device outlives it.
    ~GpuPipelines();

    [[nodiscard]] SDL_GPUGraphicsPipeline* Sprite(BlendMode blend) const;
    // The pipeline of the key: made on the first ask, the same one after. The error names the key and SDL's reason.
    [[nodiscard]] Core::Expected<SDL_GPUGraphicsPipeline*, std::string> Model(const ModelPipelineKey& key);
    // The same for a skinned draw, whose vertices are a mesh's rest corners (Render::SkinnedCorner).
    [[nodiscard]] Core::Expected<SDL_GPUGraphicsPipeline*, std::string> SkinnedModel(const ModelPipelineKey& key);
    // How many distinct keys Model has built.
    [[nodiscard]] std::size_t ModelPipelinesBuilt() const;

private:
    static constexpr std::size_t SpriteBlendCount = 3;
    static constexpr std::size_t ModelBlendCount = 8;
    // The key's flags: cull, depth test, depth write.
    static constexpr std::size_t ModelFlagCombinations = 8;
    static constexpr std::size_t ModelPipelineCount = ModelBlendCount * ModelFlagCombinations;

    GpuPipelines(SDL_GPUDevice* device, SDL_GPUTextureFormat color, SDL_GPUTextureFormat depth, GpuShader spriteVertex,
                 GpuShader spriteFragment, GpuShader modelVertex, GpuShader modelFragment,
                 GpuShader skinnedModelVertex);
    void ReleasePipelines();
    // The model's pipeline of `key`, or the skinned model's.
    [[nodiscard]] Core::Expected<SDL_GPUGraphicsPipeline*, std::string> ModelPipeline(const ModelPipelineKey& key,
                                                                                      bool skinned);

    SDL_GPUDevice* m_device;
    SDL_GPUTextureFormat m_color;
    SDL_GPUTextureFormat m_depth;
    GpuShader m_spriteVertex;
    GpuShader m_spriteFragment;
    GpuShader m_modelVertex;
    GpuShader m_modelFragment;
    GpuShader m_skinnedModelVertex;
    std::array<SDL_GPUGraphicsPipeline*, SpriteBlendCount> m_sprites{};
    std::array<SDL_GPUGraphicsPipeline*, ModelPipelineCount> m_models{};
    std::array<SDL_GPUGraphicsPipeline*, ModelPipelineCount> m_skinnedModels{};
};
} // namespace Client::Render::Gpu
