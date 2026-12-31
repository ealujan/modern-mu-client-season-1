#pragma once

#include "Core/Expected.h"
#include "GpuApi.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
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

// The pipeline a model draw command needs.
[[nodiscard]] ModelPipelineKey PipelineKeyOf(const ModelDrawCommand& command);

// Makes a pipeline as SDL_CreateGPUGraphicsPipeline does: null, with SDL's error set, when it cannot.
using GpuPipelineMaker =
    std::function<SDL_GPUGraphicsPipeline*(SDL_GPUDevice*, const SDL_GPUGraphicsPipelineCreateInfo*)>;
// Makes one of the programs, as CreateGpuShader does.
using GpuShaderMaker = std::function<Core::Expected<GpuShader, std::string>(const GpuDevice&, GpuProgram)>;

// How GpuPipelines makes the skinned model's vertex shader and its pipelines: as the others, in the game. A test gives
// makers that fail, to see what is drawn without them.
struct GpuSkinnedMakers
{
    GpuShaderMaker shader = CreateGpuShader;
    GpuPipelineMaker pipeline = SDL_CreateGPUGraphicsPipeline;
};

// What a set of pipelines is for: the frame as it always was, the scene with its effects (SceneModel.frag.hlsl, and the
// target's alpha counting what glows), or the depth alone of what writes it.
enum class GpuPipelineUse : std::uint8_t
{
    Frame,
    Scene,
    Depth,
    // The depth from the sun: pushed a little away from it, and of both faces.
    SunDepth,
};

struct GpuPipelineLook
{
    GpuPipelineUse use = GpuPipelineUse::Frame;
    SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1;
};

// The shaders and the pipelines made from them, for a frame whose color and depth targets have the given formats: one
// per BlendMode for the 2D and one per GuiBlend for the GUI (no depth), made at Create, and two per
// ModelPipelineKey for the 3D, the model's and the skinned model's (SkinnedModel.vert.hlsl with the model's fragment
// shader), each made the first time a draw asks for it. The sprite pipelines draw in the model's render pass, so they
// declare the depth target and ignore it.
class GPU_API GpuPipelines
{
public:
    // The error names the pipeline that failed (the sprite's blend) and SDL's reason. The skinned model's shader and
    // pipelines come from `skinned`'s makers; a skinned shader it cannot make leaves the pipelines without skinning
    // (CanSkin) instead of failing.
    [[nodiscard]] static Core::Expected<GpuPipelines, std::string>
    Create(const GpuDevice& device, SDL_GPUTextureFormat color, SDL_GPUTextureFormat depth,
           GpuSkinnedMakers skinned = {}, GpuPipelineLook look = {});
    GpuPipelines(const GpuPipelines&) = delete;
    GpuPipelines& operator=(const GpuPipelines&) = delete;
    GpuPipelines(GpuPipelines&& other) noexcept;
    GpuPipelines& operator=(GpuPipelines&&) = delete;
    // Releases the pipelines, then the shaders; the device outlives it.
    ~GpuPipelines();

    [[nodiscard]] SDL_GPUGraphicsPipeline* Sprite(BlendMode blend) const;
    // GlGuiRenderer's state for a GuiVertex with `blend`: (ONE, ONE_MINUS_SRC_ALPHA) for Premultiplied, the 2D's for
    // the others (Alpha and AlphaNoTest blend alike: the test is a uniform).
    [[nodiscard]] SDL_GPUGraphicsPipeline* Gui(GuiBlend blend) const;
    // The pipeline of the key: made on the first ask, the same one after. The error names the key and SDL's reason.
    [[nodiscard]] Core::Expected<SDL_GPUGraphicsPipeline*, std::string> Model(const ModelPipelineKey& key);
    // The same for a skinned draw, whose vertices are a mesh's rest corners (Render::SkinnedCorner).
    [[nodiscard]] Core::Expected<SDL_GPUGraphicsPipeline*, std::string> SkinnedModel(const ModelPipelineKey& key);
    // Whether the skinned model's vertex shader was made. Without it SkinnedModel fails for every key, with
    // SkinnedShaderError, which only pipelines that cannot skin have.
    [[nodiscard]] bool CanSkin() const;
    [[nodiscard]] const std::string& SkinnedShaderError() const;
    // How many distinct keys Model has built.
    [[nodiscard]] std::size_t ModelPipelinesBuilt() const;

private:
    static constexpr std::size_t SpriteBlendCount = 3;
    static constexpr std::size_t ModelBlendCount = 8;
    // The key's flags: cull, depth test, depth write.
    static constexpr std::size_t ModelFlagCombinations = 8;
    static constexpr std::size_t ModelPipelineCount = ModelBlendCount * ModelFlagCombinations;

    GpuPipelines(SDL_GPUDevice* device, SDL_GPUTextureFormat color, SDL_GPUTextureFormat depth, GpuShader spriteVertex,
                 GpuShader spriteFragment, GpuShader guiVertex, GpuShader guiFragment, GpuShader modelVertex,
                 GpuShader modelFragment, Core::Expected<GpuShader, std::string> skinnedModelVertex,
                 GpuPipelineMaker makeSkinnedPipeline, GpuPipelineLook look);
    void ReleasePipelines();
    // The GUI's pipelines, one per GuiBlend. The error names the blend and SDL's reason.
    [[nodiscard]] Core::Expected<void, std::string> CreateGuiPipelines(const GpuDevice& device);
    // The model's pipeline of `key`, or the skinned model's.
    [[nodiscard]] Core::Expected<SDL_GPUGraphicsPipeline*, std::string> ModelPipeline(const ModelPipelineKey& key,
                                                                                      bool skinned);

    SDL_GPUDevice* m_device;
    SDL_GPUTextureFormat m_color;
    SDL_GPUTextureFormat m_depth;
    GpuShader m_spriteVertex;
    GpuShader m_spriteFragment;
    GpuShader m_guiVertex;
    GpuShader m_guiFragment;
    GpuShader m_modelVertex;
    GpuShader m_modelFragment;
    // The skinned model's vertex shader, or why it could not be made.
    Core::Expected<GpuShader, std::string> m_skinnedModelVertex;
    GpuPipelineMaker m_makeSkinnedPipeline;
    GpuPipelineLook m_look;
    std::array<SDL_GPUGraphicsPipeline*, SpriteBlendCount> m_sprites{};
    std::array<SDL_GPUGraphicsPipeline*, GuiBlendCount> m_guis{};
    std::array<SDL_GPUGraphicsPipeline*, ModelPipelineCount> m_models{};
    std::array<SDL_GPUGraphicsPipeline*, ModelPipelineCount> m_skinnedModels{};
};
} // namespace Client::Render::Gpu
