#include "Render/Gpu/GpuFrameTarget.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Diagnostics/Profiler.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureEnvMode.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
// GL's default framebuffer has 16 bits of depth (Platform/Sdl/Window.cpp), and D16_UNORM is a depth target everywhere.
constexpr SDL_GPUTextureFormat DepthFormat = SDL_GPU_TEXTUREFORMAT_D16_UNORM;

// The uniforms of Render/Gpu/Shaders/*.hlsl, laid out as their cbuffers.
struct SpriteVertexUniforms
{
    glm::mat4 projection{1.0f};
};
static_assert(sizeof(SpriteVertexUniforms) == 64);

struct SpriteFragmentUniforms
{
    std::int32_t textured = 0;
    std::int32_t alphaTest = 0;
    std::int32_t unused[2] = {};
};
static_assert(sizeof(SpriteFragmentUniforms) == 16);

struct ModelVertexUniforms
{
    glm::mat4 viewProjection{1.0f};
    glm::vec3 eyeDepthAxis{0.0f, 0.0f, 1.0f};
    float eyeDepthOffset = 0.0f;
};
static_assert(sizeof(ModelVertexUniforms) == 80);

struct ModelFragmentUniforms
{
    std::int32_t textured = 0;
    std::int32_t alphaTest = 0;
    std::int32_t textureAdd = 0;
    std::int32_t fog = 0;
    glm::vec3 fogColor{};
    float fogStart = 0.0f;
    float fogEnd = 1.0f;
    float unused[3] = {};
};
static_assert(sizeof(ModelFragmentUniforms) == 48);

template <class T> bool Same(const std::optional<T>& pushed, const T& next)
{
    return pushed.has_value() && std::memcmp(&*pushed, &next, sizeof(T)) == 0;
}

// GL's viewport counts y from the bottom; SDL GPU's from the top.
SDL_GPUViewport ViewportFromGl(int x, int y, int width, int height, Core::PixelSize target)
{
    return SDL_GPUViewport{.x = static_cast<float>(x),
                           .y = static_cast<float>(target.height - (y + height)),
                           .w = static_cast<float>(width),
                           .h = static_cast<float>(height),
                           .min_depth = 0.0f,
                           .max_depth = 1.0f};
}

// GlModelRenderer::SetViewProjection.
ModelVertexUniforms ModelVertexUniformsFor(const Pass3D& pass, ModelCoordinateSpace space)
{
    if (space == ModelCoordinateSpace::Eye)
        return ModelVertexUniforms{.viewProjection = pass.projection};
    return ModelVertexUniforms{.viewProjection = pass.projection * pass.view,
                               .eyeDepthAxis = {pass.view[0][2], pass.view[1][2], pass.view[2][2]},
                               .eyeDepthOffset = pass.view[3][2]};
}

template <class Vertex> std::span<const std::byte> BytesOf(std::span<const Vertex> vertices)
{
    return std::as_bytes(vertices);
}
} // namespace

GpuFrameTarget::GpuFrameTarget(GpuDevice& device, GpuTextureTable& textures, GpuPipelines pipelines,
                               std::function<Core::PixelSize()> screen, Core::Log& log)
    : m_device(device), m_textures(textures), m_pipelines(std::move(pipelines)), m_screen(std::move(screen)),
      m_log(log), m_spriteVertices(device.Device()), m_modelVertices(device.Device())
{
}

Core::Expected<std::unique_ptr<GpuFrameTarget>, std::string>
GpuFrameTarget::Create(GpuDevice& device, GpuTextureTable& textures, Frame::RasterizerFactory fonts,
                       std::function<Core::PixelSize()> screen, Core::Log& log)
{
    auto pipelines = GpuPipelines::Create(device, device.SwapchainFormat(), DepthFormat);
    if (!pipelines.HasValue())
        return Core::Unexpected(pipelines.Error());
    const Core::PixelSize first = screen();
    std::unique_ptr<GpuFrameTarget> target(
        new GpuFrameTarget(device, textures, std::move(pipelines).Value(), std::move(screen), log));
    auto text = Frame::SceneText::Create(textures, target->m_sprites, std::move(fonts), first, log);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    target->m_text = std::move(text).Value();
    return target;
}

GpuFrameTarget::~GpuFrameTarget()
{
    if (m_commands != nullptr)
        EndTheFrame(false);
    if (m_depth != nullptr)
        SDL_ReleaseGPUTexture(m_device.Device(), m_depth);
}

void GpuFrameTarget::SetBackground(const glm::vec3& color)
{
    m_background = color;
}

Frame::SceneCanvas& GpuFrameTarget::BeginFrame(Core::Duration frameClock)
{
    if (m_commands != nullptr)
        EndTheFrame(false);
    const Core::PixelSize screen = m_screen();
    m_text->FollowScreenLayout(screen);
    m_commands = SDL_AcquireGPUCommandBuffer(m_device.Device());
    if (m_commands == nullptr)
        m_log.Error("SDL GPU no dio el command buffer del frame: {}", SDL_GetError());
    m_swapchain = nullptr;
    m_tookSwapchain = false;
    m_colorCleared = false;
    m_depthCleared = false;
    m_spriteVertices.StartFrame();
    m_modelVertices.StartFrame();
    m_sprites.Begin(screen);
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.emplace(Frame::SceneCanvas{.sprites = m_sprites,
                                        .text = m_text->Drawer(),
                                        .world = m_world,
                                        .models = m_models,
                                        .flushSprites = [this] { FlushSprites(); },
                                        .flushModels = [this] { FlushModels(); },
                                        .screen = screen,
                                        .frameClock = frameClock});
    return *m_canvas;
}

void GpuFrameTarget::Present()
{
    MU_PROFILE_ZONE("Present");
    FlushModels();
    FlushSprites();
    EndTheFrame(true);
    ++m_counts.frames;
}

void GpuFrameTarget::Discard()
{
    EndTheFrame(false);
    m_sprites.Begin(m_sprites.PixelScreen());
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.reset();
}

const Render::Text::ITextMeasure& GpuFrameTarget::TextMeasure() const
{
    return m_text->Drawer();
}

GpuFrameCounts GpuFrameTarget::TakeCounts()
{
    return std::exchange(m_counts, GpuFrameCounts{});
}

void GpuFrameTarget::EndTheFrame(bool present)
{
    if (m_commands == nullptr)
        return;
    // Presenting clears what nothing drew, as GL's BeginFrame does. A frame that took its swapchain texture must be
    // submitted even when discarded; one that did not is cancelled.
    if (present && TakeTheSwapchain() && !m_colorCleared)
    {
        if (SDL_GPURenderPass* pass = BeginPass(false, false); pass != nullptr)
            SDL_EndGPURenderPass(pass);
    }
    if (m_tookSwapchain || present)
    {
        const auto start = std::chrono::steady_clock::now();
        if (!SDL_SubmitGPUCommandBuffer(m_commands))
            m_log.Error("SDL GPU no mandó el frame: {}", SDL_GetError());
        m_counts.submitTime += std::chrono::duration_cast<Core::Duration>(std::chrono::steady_clock::now() - start);
    }
    else
    {
        SDL_CancelGPUCommandBuffer(m_commands);
    }
    m_commands = nullptr;
    m_swapchain = nullptr;
}

bool GpuFrameTarget::TakeTheSwapchain()
{
    if (m_commands == nullptr)
        return false;
    if (m_tookSwapchain)
        return m_swapchain != nullptr;
    m_tookSwapchain = true;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    const auto start = std::chrono::steady_clock::now();
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(m_commands, m_device.Window(), &m_swapchain, &width, &height))
    {
        m_log.Error("SDL GPU no dio la textura de la ventana: {}", SDL_GetError());
        m_swapchain = nullptr;
    }
    m_counts.acquireWait += std::chrono::duration_cast<Core::Duration>(std::chrono::steady_clock::now() - start);
    if (m_swapchain == nullptr)
        return false;
    m_target = Core::PixelSize{static_cast<int>(width), static_cast<int>(height)};
    if (m_depth == nullptr || m_depthSize.width != m_target.width || m_depthSize.height != m_target.height)
    {
        if (m_depth != nullptr)
            SDL_ReleaseGPUTexture(m_device.Device(), m_depth);
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = DepthFormat;
        info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        m_depth = SDL_CreateGPUTexture(m_device.Device(), &info);
        m_depthSize = m_target;
        m_depthCleared = false;
        if (m_depth == nullptr)
            m_log.Error("SDL GPU no creó la textura de profundidad: {}", SDL_GetError());
    }
    return true;
}

SDL_GPURenderPass* GpuFrameTarget::BeginPass(bool withDepth, bool clearDepth)
{
    SDL_GPUColorTargetInfo color{};
    color.texture = m_swapchain;
    color.clear_color = SDL_FColor{m_background.x, m_background.y, m_background.z, 1.0f};
    color.load_op = m_colorCleared ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    m_colorCleared = true;
    SDL_GPUDepthStencilTargetInfo depth{};
    if (withDepth)
    {
        depth.texture = m_depth;
        depth.clear_depth = 1.0f;
        depth.load_op = !m_depthCleared || clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        m_depthCleared = true;
    }
    ++m_counts.renderPasses;
    return SDL_BeginGPURenderPass(m_commands, &color, 1, withDepth ? &depth : nullptr);
}

const GpuTexture* GpuFrameTarget::FindTexture(std::optional<TextureSlot> slot, bool& missing)
{
    missing = false;
    if (!slot.has_value())
        return nullptr;
    const GpuTexture* texture = m_textures.Find(*slot);
    if (texture == nullptr)
    {
        missing = true;
        if (m_warnedSlots.insert(slot->value).second)
            m_log.Warning("el slot {:#x} no tiene textura", slot->value);
    }
    return texture;
}

void GpuFrameTarget::FlushSprites()
{
    MU_PROFILE_ZONE("FlushSprites");
    if (!m_sprites.Vertices().empty())
    {
        DrawSprites();
        ++m_counts.spriteFlushes;
        m_counts.spriteVertices += m_sprites.Vertices().size();
        m_counts.spriteDraws += m_sprites.Commands().size();
    }
    m_sprites.Restart();
}

void GpuFrameTarget::FlushModels()
{
    MU_PROFILE_ZONE("FlushModels");
    if (m_models.InitializesMaterial() || !m_models.Commands().empty())
    {
        DrawModels();
        ++m_counts.modelFlushes;
        m_counts.modelVertices += m_models.Vertices().size();
        for (const ModelDrawCommand& command : m_models.Commands())
            m_counts.modelDraws += command.operation == ModelStateOperation::Draw ? 1U : 0U;
    }
    const auto state = m_models.State();
    m_models.Begin(m_models.Pass(), false);
    m_models.SetState(state);
}

// GlSpriteRenderer::Draw: no depth, no culling, a blend per command; a missing texture skips its command.
void GpuFrameTarget::DrawSprites()
{
    if (!TakeTheSwapchain())
        return;
    auto binding = m_spriteVertices.Upload(m_commands, BytesOf(m_sprites.Vertices()));
    if (!binding.HasValue())
    {
        m_log.Error("{}", binding.Error());
        return;
    }
    SDL_GPURenderPass* pass = BeginPass(false, false);
    if (pass == nullptr)
        return;
    const Core::PixelSize screen = m_sprites.PixelScreen();
    const SDL_GPUViewport viewport = ViewportFromGl(0, 0, screen.width, screen.height, m_target);
    SDL_SetGPUViewport(pass, &viewport);
    SDL_BindGPUVertexBuffers(pass, 0, &binding.Value(), 1);
    const SpriteVertexUniforms vertexUniforms{
        .projection = glm::ortho(0.0f, static_cast<float>(screen.width), 0.0f, static_cast<float>(screen.height))};
    SDL_PushGPUVertexUniformData(m_commands, 0, &vertexUniforms, sizeof(vertexUniforms));
    SDL_GPUGraphicsPipeline* bound = nullptr;
    std::optional<SpriteFragmentUniforms> pushed;
    SDL_GPUTextureSamplerBinding boundTexture{};
    for (const DrawCommand& command : m_sprites.Commands())
    {
        bool missing = false;
        const GpuTexture* texture = FindTexture(command.texture, missing);
        if (missing)
            continue;
        SDL_GPUGraphicsPipeline* pipeline = m_pipelines.Sprite(command.blend);
        if (pipeline != bound)
        {
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            bound = pipeline;
        }
        const SpriteFragmentUniforms uniforms{.textured = texture != nullptr ? 1 : 0,
                                              .alphaTest = command.alphaTest ? 1 : 0};
        if (!Same(pushed, uniforms))
        {
            SDL_PushGPUFragmentUniformData(m_commands, 0, &uniforms, sizeof(uniforms));
            pushed = uniforms;
        }
        const SDL_GPUTextureSamplerBinding sampler = (texture != nullptr ? *texture : m_textures.White()).Binding();
        if (sampler.texture != boundTexture.texture || sampler.sampler != boundTexture.sampler)
        {
            SDL_BindGPUFragmentSamplers(pass, 0, &sampler, 1);
            boundTexture = sampler;
        }
        SDL_DrawGPUPrimitives(pass, static_cast<std::uint32_t>(command.vertexCount), 1,
                              static_cast<std::uint32_t>(command.firstVertex), 0);
    }
    SDL_EndGPURenderPass(pass);
}

// GlModelRenderer::Draw. Each draw command carries its whole state (SetDrawState, the texture, the alpha test, the
// texture env and the fog), so the commands that only change state draw nothing here either.
void GpuFrameTarget::DrawModels()
{
    if (!TakeTheSwapchain() || m_depth == nullptr)
        return;
    std::optional<SDL_GPUBufferBinding> binding;
    if (!m_models.Vertices().empty())
    {
        auto uploaded = m_modelVertices.Upload(m_commands, BytesOf(m_models.Vertices()));
        if (!uploaded.HasValue())
        {
            m_log.Error("{}", uploaded.Error());
            return;
        }
        binding = uploaded.Value();
    }
    const Pass3D& pass3d = m_models.Pass();
    SDL_GPURenderPass* pass = BeginPass(true, m_models.InitializesMaterial() && pass3d.clearDepth);
    if (pass == nullptr)
        return;
    if (!binding || pass3d.viewport.z <= 0 || pass3d.viewport.w <= 0)
    {
        SDL_EndGPURenderPass(pass);
        return;
    }
    const SDL_GPUViewport viewport =
        ViewportFromGl(pass3d.viewport.x, pass3d.viewport.y, pass3d.viewport.z, pass3d.viewport.w, m_target);
    SDL_SetGPUViewport(pass, &viewport);
    SDL_BindGPUVertexBuffers(pass, 0, &*binding, 1);
    SDL_GPUGraphicsPipeline* bound = nullptr;
    std::optional<ModelCoordinateSpace> space;
    std::optional<ModelFragmentUniforms> pushed;
    SDL_GPUTextureSamplerBinding boundTexture{};
    for (const ModelDrawCommand& command : m_models.Commands())
    {
        if (command.operation != ModelStateOperation::Draw)
            continue;
        const ModelDrawState& state = command.state;
        bool missing = false;
        const GpuTexture* texture = FindTexture(state.texture, missing);
        const bool legacyCull = state.blend == ModelBlend::Opaque || state.blend == ModelBlend::Shadow;
        const bool legacyWrite = state.blend == ModelBlend::Opaque || state.blend == ModelBlend::Alpha;
        SDL_GPUGraphicsPipeline* pipeline =
            m_pipelines.Model(ModelPipelineKey{.blend = state.blend,
                                               .cull = state.cullEnabled.value_or(legacyCull),
                                               .depthTest = state.depthTest,
                                               .depthWrite = state.depthWrite.value_or(legacyWrite)});
        if (pipeline == nullptr)
        {
            m_log.Error("SDL GPU no armó un pipeline del 3D: {}", SDL_GetError());
            continue;
        }
        if (pipeline != bound)
        {
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            bound = pipeline;
        }
        if (space != state.space)
        {
            space = state.space;
            const ModelVertexUniforms uniforms = ModelVertexUniformsFor(pass3d, state.space);
            SDL_PushGPUVertexUniformData(m_commands, 0, &uniforms, sizeof(uniforms));
        }
        ModelFragmentUniforms uniforms{.textured = texture != nullptr && state.texture2d.value_or(true) ? 1 : 0,
                                       .alphaTest = state.alphaTest.value_or(state.blend == ModelBlend::Alpha) ? 1 : 0,
                                       .textureAdd = command.textureEnv == TextureEnvMode::Add ? 1 : 0};
        if (command.fog.has_value())
        {
            uniforms.fog = 1;
            uniforms.fogColor = command.fog->color;
            uniforms.fogStart = command.fog->start;
            uniforms.fogEnd = command.fog->end;
        }
        if (!Same(pushed, uniforms))
        {
            SDL_PushGPUFragmentUniformData(m_commands, 0, &uniforms, sizeof(uniforms));
            pushed = uniforms;
        }
        const SDL_GPUTextureSamplerBinding sampler = (texture != nullptr ? *texture : m_textures.White()).Binding();
        if (sampler.texture != boundTexture.texture || sampler.sampler != boundTexture.sampler)
        {
            SDL_BindGPUFragmentSamplers(pass, 0, &sampler, 1);
            boundTexture = sampler;
        }
        SDL_DrawGPUPrimitives(pass, static_cast<std::uint32_t>(command.vertexCount), 1,
                              static_cast<std::uint32_t>(command.firstVertex), 0);
    }
    SDL_EndGPURenderPass(pass);
}

std::vector<std::uint8_t> GpuScreenReader::ReadTheScreen(Core::PixelSize screen)
{
    return std::vector<std::uint8_t>(static_cast<std::size_t>(screen.width) * static_cast<std::size_t>(screen.height) *
                                     3U);
}
} // namespace Client::Render::Gpu
