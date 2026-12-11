#include "Render/Gpu/GpuFrameTarget.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Diagnostics/Profiler.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuVertexRing.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/ModelBatch.h"
#include "Render/RenderScale.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_properties.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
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
constexpr SDL_GPUTextureFormat ColorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
// glClear's depth: GL's default glClearDepth.
constexpr float FarDepth = 1.0f;
constexpr float OpaqueAlpha = 1.0f;
// The programs have one vertex buffer, one uniform buffer per stage and one sampler, each in the first slot
// (Shaders/*.hlsl); the skinned one reads its palettes in the first storage slot and its draw's uniforms in the second.
constexpr std::uint32_t FirstSlot = 0;
constexpr std::uint32_t SkinnedDrawSlot = 1;
// Direct3D 12 copies texture rows 256 bytes apart (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT); SDL warns on any other pitch.
constexpr std::uint32_t RowPitchAlignment = 256;
constexpr std::uint32_t RgbaBytes = 4;
constexpr std::size_t RgbBytes = 3;

// The cbuffers of Shaders/*.hlsl, byte for byte. Vulkan 1.0's uniform layout puts a float3 on 16 bytes, so no float3
// straddles a 16-byte boundary here.
struct SpriteVertexUniforms
{
    glm::mat4 projection{1.0f};
};
static_assert(sizeof(SpriteVertexUniforms) == 64);

struct SpriteFragmentUniforms
{
    std::int32_t textured = 0;
    std::int32_t alphaTest = 0;
    std::int32_t unused0 = 0;
    std::int32_t unused1 = 0;
};
static_assert(sizeof(SpriteFragmentUniforms) == 16);

struct ModelVertexUniforms
{
    glm::mat4 viewProjection{1.0f};
    glm::vec3 eyeDepthAxis{0.0f, 0.0f, 1.0f};
    float eyeDepthOffset = 0.0f;
};
static_assert(sizeof(ModelVertexUniforms) == 80);
static_assert(offsetof(ModelVertexUniforms, eyeDepthAxis) == 64);

struct ModelFragmentUniforms
{
    std::int32_t textured = 0;
    std::int32_t alphaTest = 0;
    std::int32_t textureAdd = 0;
    std::int32_t fog = 0;
    glm::vec3 fogColor{0.0f};
    float fogStart = 0.0f;
    float fogEnd = 0.0f;
    float unused0 = 0.0f;
    float unused1 = 0.0f;
    float unused2 = 0.0f;
};
static_assert(sizeof(ModelFragmentUniforms) == 48);
static_assert(offsetof(ModelFragmentUniforms, fogColor) == 16);
static_assert(offsetof(ModelFragmentUniforms, fogEnd) == 32);

std::int32_t Flag(bool value)
{
    return value ? 1 : 0;
}

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuSpriteUniforms& uniforms)
{
    const SpriteVertexUniforms vertex{.projection = uniforms.projection};
    const SpriteFragmentUniforms fragment{.textured = Flag(uniforms.textured), .alphaTest = Flag(uniforms.alphaTest)};
    SDL_PushGPUVertexUniformData(commands, FirstSlot, &vertex, sizeof(vertex));
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, &fragment, sizeof(fragment));
}

void PushUniforms(SDL_GPUCommandBuffer* commands, const GpuModelUniforms& uniforms)
{
    const ModelVertexUniforms vertex{.viewProjection = uniforms.viewProjection,
                                     .eyeDepthAxis = uniforms.eyeDepthAxis,
                                     .eyeDepthOffset = uniforms.eyeDepthOffset};
    ModelFragmentUniforms fragment{.textured = Flag(uniforms.textured),
                                   .alphaTest = Flag(uniforms.alphaTest),
                                   .textureAdd = Flag(uniforms.textureAdd)};
    if (uniforms.fog.has_value())
    {
        fragment.fog = Flag(true);
        fragment.fogColor = uniforms.fog->color;
        fragment.fogStart = uniforms.fog->start;
        fragment.fogEnd = uniforms.fog->end;
    }
    SDL_PushGPUVertexUniformData(commands, FirstSlot, &vertex, sizeof(vertex));
    SDL_PushGPUFragmentUniformData(commands, FirstSlot, &fragment, sizeof(fragment));
}

// A skinned model's program reads the model's uniforms too, in the same slots.
bool SameUniforms(const GpuQueuedDraw& a, const GpuQueuedDraw& b)
{
    const bool sprites = a.kind == GpuDrawKind::Sprite;
    if (sprites != (b.kind == GpuDrawKind::Sprite))
        return false;
    return sprites ? a.sprite == b.sprite : a.model == b.model;
}

// OpenGL's window asks for 24 bits of depth (Platform::Sdl::GlDepthBits), and nearly coplanar surfaces resolve alike
// only at the same precision (the parity test pins it). So the frame takes 24 bits where the device can use them as a
// depth target, else 32-bit float.
SDL_GPUTextureFormat DepthFormatOf(const GpuDevice& device)
{
    const bool d24 = SDL_GPUTextureSupportsFormat(device.Device(), SDL_GPU_TEXTUREFORMAT_D24_UNORM,
                                                  SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    return d24 ? SDL_GPU_TEXTUREFORMAT_D24_UNORM : SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
}

// D3D12 warns (and clears slower) when a render target clears to a value other than the one it was created with, and
// SDL gives every target an optimized clear value of 0. The properties are ignored on the other backends.
SDL_GPUTexture* CreateTarget(SDL_GPUDevice* device, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage,
                             Core::PixelSize area, SDL_PropertiesID clearValues)
{
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<std::uint32_t>(area.width);
    info.height = static_cast<std::uint32_t>(area.height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.props = clearValues;
    return SDL_CreateGPUTexture(device, &info);
}

// The color texture, made to clear to `background` at alpha 1: what RecordPass clears it to.
SDL_GPUTexture* CreateColorTarget(SDL_GPUDevice* device, Core::PixelSize area, const glm::vec3& background)
{
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_R_FLOAT, background.x);
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_G_FLOAT, background.y);
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_B_FLOAT, background.z);
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_A_FLOAT, OpaqueAlpha);
    // The color is the blit's source too, which samples it.
    SDL_GPUTexture* texture = CreateTarget(
        device, ColorFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, area, props);
    SDL_DestroyProperties(props);
    return texture;
}

// The depth texture, made to clear to the far plane: what RecordPass clears it to.
SDL_GPUTexture* CreateDepthTarget(SDL_GPUDevice* device, Core::PixelSize area, SDL_GPUTextureFormat format)
{
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_DEPTH_FLOAT, FarDepth);
    SDL_GPUTexture* texture = CreateTarget(device, format, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, area, props);
    SDL_DestroyProperties(props);
    return texture;
}

bool IsEmpty(Core::PixelSize size)
{
    return size.width <= 0 || size.height <= 0;
}

std::uint32_t RowPitchOf(Core::PixelSize size)
{
    const std::uint32_t rowBytes = static_cast<std::uint32_t>(size.width) * RgbaBytes;
    return (rowBytes + RowPitchAlignment - 1) / RowPitchAlignment * RowPitchAlignment;
}

// IScreenReader's picture from downloaded RGBA rows, top row first and `pitch` bytes apart: RGB, the bottom row first,
// without padding.
std::vector<std::uint8_t> RgbFromTheBottom(const std::uint8_t* rows, std::uint32_t pitch, Core::PixelSize size)
{
    const auto width = static_cast<std::size_t>(size.width);
    const auto height = static_cast<std::size_t>(size.height);
    std::vector<std::uint8_t> pixels(width * height * RgbBytes);
    for (std::size_t row = 0; row < height; ++row)
    {
        const std::uint8_t* source = rows + (height - 1 - row) * pitch;
        std::uint8_t* target = pixels.data() + row * width * RgbBytes;
        for (std::size_t column = 0; column < width; ++column)
        {
            std::memcpy(target + column * RgbBytes, source + column * RgbaBytes, RgbBytes);
        }
    }
    return pixels;
}

std::string SdlFailure(const char* step)
{
    return std::format("no se pudo {} en SDL GPU: {}", step, SDL_GetError());
}

struct TransferBufferRelease
{
    SDL_GPUDevice* device;

    void operator()(SDL_GPUTransferBuffer* buffer) const
    {
        SDL_ReleaseGPUTransferBuffer(device, buffer);
    }
};

struct FenceRelease
{
    SDL_GPUDevice* device;

    void operator()(SDL_GPUFence* fence) const
    {
        SDL_ReleaseGPUFence(device, fence);
    }
};
} // namespace

struct GpuFrameTarget::PassState
{
    SDL_GPUCommandBuffer* commands = nullptr;
    SDL_GPURenderPass* pass = nullptr;
    VertexBindings vertices;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    std::optional<GpuViewport> viewport{};
    const SDL_GPUBuffer* boundVertices = nullptr;
    bool palettesBound = false;
    const GpuTexture* texture = nullptr;
    // The draw whose uniforms were pushed last.
    const GpuQueuedDraw* uniforms = nullptr;
    // The size of the textures the pass draws into: the queue's viewports are the frame's, scaled to it.
    Core::PixelSize area{};
};

struct GpuFrameTarget::PassTarget
{
    SDL_GPUTexture* color = nullptr;
    SDL_GPUTexture* depth = nullptr;
    Core::PixelSize area{};
    bool loadColor = false;
    bool clearDepth = false;
};

Core::Expected<std::unique_ptr<GpuFrameTarget>, std::string>
GpuFrameTarget::Create(GpuDevice& device, GpuTextureTable& textures, Frame::RasterizerFactory fonts,
                       std::function<Core::PixelSize()> screen, Core::IClock& clock, Core::Log& log,
                       int renderScalePercent, int sharpnessPercent, const GpuFsrFactory& fsr,
                       const GpuSkinningOptions& skinning)
{
    const SDL_GPUTextureFormat depthFormat = DepthFormatOf(device);
    auto pipelines = GpuPipelines::Create(device, ColorFormat, depthFormat, skinning.makers);
    if (!pipelines.HasValue())
    {
        return Core::Unexpected(pipelines.Error());
    }
    if (!pipelines.Value().CanSkin())
        log.Warning("SDL GPU dibuja los modelos animados expandidos en la CPU: {}",
                    pipelines.Value().SkinnedShaderError());
    const Core::PixelSize first = screen();
    // The constructor is private: make_unique cannot reach it.
    std::unique_ptr<GpuFrameTarget> target(new GpuFrameTarget(device, textures, std::move(pipelines).Value(),
                                                              depthFormat, std::move(screen), clock, log,
                                                              skinning.largestPaletteBytes));
    auto text = Frame::SceneText::Create(textures, target->m_sprites, std::move(fonts), first, log);
    if (!text.HasValue())
    {
        return Core::Unexpected(text.Error());
    }
    target->m_text = std::move(text).Value();
    target->m_renderScale = renderScalePercent;
    target->m_sharpness = sharpnessPercent;
    if (renderScalePercent < MaxRenderScalePercent || sharpnessPercent > MinSharpnessPercent)
    {
        target->MakeTheFsr(fsr);
    }
    return target;
}

GpuFrameTarget::GpuFrameTarget(GpuDevice& device, GpuTextureTable& textures, GpuPipelines pipelines,
                               SDL_GPUTextureFormat depthFormat, std::function<Core::PixelSize()> screen,
                               Core::IClock& clock, Core::Log& log, std::size_t largestPaletteBytes)
    : m_device(device), m_textures(textures), m_pipelines(std::move(pipelines)), m_depthFormat(depthFormat),
      m_screen(std::move(screen)), m_clock(clock), m_log(log), m_spriteVertices(device.Device()),
      m_modelVertices(device.Device()),
      m_paletteRows(device.Device(), GpuRingOptions{.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                                                    .contents = "paletas de huesos",
                                                    .largestBytes = largestPaletteBytes}),
      m_skinnedMeshes(device.Device()), m_spriteLookup([this](TextureSlot slot) { return FindSpriteTexture(slot); }),
      m_modelLookup([this](TextureSlot slot) { return FindModelTexture(slot); }),
      m_meshLookup([this](MeshKey key) { return m_skinnedMeshes.BonesNeeded(key); })
{
}

GpuFrameTarget::~GpuFrameTarget()
{
    m_queue.Clear();
    ReleaseTargets();
}

void GpuFrameTarget::SetBackground(const glm::vec3& color)
{
    m_background = color;
}

Frame::SceneCanvas& GpuFrameTarget::BeginFrame(Core::Duration frameClock)
{
    const Core::PixelSize screen = m_screen();
    ++m_frame;
    m_skinnedMeshes.DropUnused(m_frame);
    m_text->FollowScreenLayout(screen);
    FollowTheDrawingArea(screen);
    FollowTheBackground();
    FollowTheSceneBackground();
    // A frame that never reached Present or Discard is dropped, as GL's next clear drops it.
    m_queue.Clear();
    m_cleared = false;
    m_sceneState = SceneState::Open;
    m_frameBackground = m_background;
    m_sprites.Begin(screen);
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.emplace(Frame::SceneCanvas{.sprites = m_sprites,
                                        .text = m_text->Drawer(),
                                        .world = m_world,
                                        .models = m_models,
                                        .flushSprites = [this] { FlushSprites(); },
                                        .flushModels = [this] { FlushModels(); },
                                        .endScene = [this] { EndScene(); },
                                        .screen = screen,
                                        .frameClock = frameClock});
    return *m_canvas;
}

// Leftovers of a 3D pass without its end are queued before the 2D, which goes on top.
void GpuFrameTarget::Present()
{
    MU_PROFILE_ZONE("Present");
    FlushModels();
    FlushSprites();
    if (HasTargets())
    {
        DrawToTheWindow();
    }
    m_queue.Clear();
    ++m_counts.frames;
}

void GpuFrameTarget::Discard()
{
    m_queue.Clear();
    m_sceneState = SceneState::Open;
    m_sprites.Begin(m_sprites.PixelScreen());
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.reset();
}

const Render::Text::ITextMeasure& GpuFrameTarget::TextMeasure() const
{
    return m_text->Drawer();
}

Frame::FrameCounts GpuFrameTarget::TakeCounts()
{
    return std::exchange(m_counts, Frame::FrameCounts{});
}

void GpuFrameTarget::FlushSprites()
{
    MU_PROFILE_ZONE("FlushSprites");
    if (!m_sprites.Vertices().empty())
    {
        const std::size_t before = m_queue.DrawCount();
        m_queue.AddSprites(m_sprites, m_spriteLookup);
        ++m_counts.spriteFlushes;
        m_counts.spriteVertices += m_sprites.Vertices().size();
        m_counts.spriteDraws += m_queue.DrawCount() - before;
    }
    m_sprites.Restart();
}

// Without the skinned shader, which Create logged, every flush expands its skinned draws.
const ModelBatch& GpuFrameTarget::ModelsToDraw()
{
    if (m_models.SkinnedDrawCount() == 0)
        return m_models;
    if (m_pipelines.CanSkin())
    {
        auto prepared = PrepareSkinning();
        if (prepared.HasValue())
            return m_models;
        if (!std::exchange(m_expandedOnTheCpu, true))
            m_log.Warning("los modelos animados que la GPU no puede dibujar se dibujan expandidos en la CPU: {}",
                          prepared.Error());
    }
    ExpandSkinnedDraws(m_models, m_expandedModels);
    return m_expandedModels;
}

// A bone's three palette rows take the bytes of its Math::BoneTransform (Render/Skin/PaletteRows.h).
Core::Expected<void, std::string> GpuFrameTarget::PrepareSkinning()
{
    if (auto made = MakeSkinnedPipelines(); !made.HasValue())
        return made;
    const std::size_t paletteBytes = m_queue.PaletteRowBytes().size() + m_models.PaletteBones().size_bytes();
    if (auto reserved = m_paletteRows.Reserve(paletteBytes); !reserved.HasValue())
        return reserved;
    return m_skinnedMeshes.Prepare(m_models, m_frame);
}

// Made at the flush, so that a pipeline SDL cannot make sends the flush to the expansion; at Present its draws would be
// lost. A later flush finds them in GpuPipelines.
Core::Expected<void, std::string> GpuFrameTarget::MakeSkinnedPipelines()
{
    for (const ModelDrawCommand& command : m_models.Commands())
    {
        if (!command.skinned.has_value())
            continue;
        if (auto pipeline = m_pipelines.SkinnedModel(PipelineKeyOf(command)); !pipeline.HasValue())
            return Core::Unexpected(pipeline.Error());
    }
    return {};
}

void GpuFrameTarget::FlushModels()
{
    MU_PROFILE_ZONE("FlushModels");
    if (m_models.InitializesMaterial() || !m_models.Commands().empty())
    {
        const std::size_t before = m_queue.DrawCount();
        const ModelBatch& drawn = ModelsToDraw();
        m_queue.AddModels(drawn, m_modelLookup, m_meshLookup);
        ++m_counts.modelFlushes;
        m_counts.modelVertices += drawn.Vertices().size();
        m_counts.skinnedDraws += m_models.SkinnedDrawCount();
        m_counts.paletteBytes += m_models.PaletteBones().size_bytes();
        m_counts.modelDraws += m_queue.DrawCount() - before;
    }
    const auto state = m_models.State();
    m_models.Begin(m_models.Pass(), false);
    m_models.SetState(state);
}

void GpuFrameTarget::EndScene()
{
    if (!EndsTheScene() || m_sceneState != SceneState::Open)
    {
        return;
    }
    FlushModels();
    FlushSprites();
    m_queue.EndScene();
}

std::shared_ptr<const GpuTexture> GpuFrameTarget::FindSpriteTexture(TextureSlot slot)
{
    std::shared_ptr<const GpuTexture> texture = m_textures.Find(slot);
    // Warn once per slot: insert reports whether it is new.
    if (texture == nullptr && m_warnedSpriteSlots.insert(slot.value).second)
    {
        m_log.Warning("el slot {:#x} no tiene textura: lo que lo usa no se dibuja", slot.value);
    }
    return texture;
}

std::shared_ptr<const GpuTexture> GpuFrameTarget::FindModelTexture(TextureSlot slot)
{
    std::shared_ptr<const GpuTexture> texture = m_textures.Find(slot);
    if (texture == nullptr && m_warnedModelSlots.insert(slot.value).second)
    {
        m_log.Warning("el slot {:#x} no tiene textura: lo que lo usa sale sin textura (Q-C29)", slot.value);
    }
    return texture;
}

void GpuFrameTarget::FollowTheDrawingArea(Core::PixelSize area)
{
    if (area == m_area)
    {
        return;
    }
    ReleaseTargets();
    m_area = area;
    if (IsEmpty(area))
    {
        return;
    }
    SDL_GPUDevice* gpu = m_device.Device();
    m_color = CreateColorTarget(gpu, area, m_background);
    m_colorBackground = m_background;
    m_depth = CreateDepthTarget(gpu, area, m_depthFormat);
    if (!HasTargets())
    {
        m_log.Error("no se pudo crear el área de dibujo de {} × {} en SDL GPU: {}", area.width, area.height,
                    SDL_GetError());
        ReleaseTargets();
        return;
    }
    MakeTheSceneTargets();
    MakeTheSharpeningTarget();
}

void GpuFrameTarget::FollowTheBackground()
{
    if (m_color == nullptr || m_colorBackground == m_background)
    {
        return;
    }
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_ReleaseGPUTexture(gpu, std::exchange(m_color, nullptr));
    m_color = CreateColorTarget(gpu, m_area, m_background);
    m_colorBackground = m_background;
    if (m_color == nullptr)
    {
        m_log.Error("no se pudo recrear la textura de color con el fondo nuevo en SDL GPU: {}", SDL_GetError());
        ReleaseTargets();
    }
}

void GpuFrameTarget::ReleaseTargets()
{
    ReleaseTheSceneTargets();
    SDL_GPUDevice* gpu = m_device.Device();
    if (m_upscaled != nullptr)
    {
        SDL_ReleaseGPUTexture(gpu, std::exchange(m_upscaled, nullptr));
    }
    if (m_color != nullptr)
    {
        SDL_ReleaseGPUTexture(gpu, std::exchange(m_color, nullptr));
    }
    if (m_depth != nullptr)
    {
        SDL_ReleaseGPUTexture(gpu, std::exchange(m_depth, nullptr));
    }
}

bool GpuFrameTarget::HasTargets() const
{
    return m_color != nullptr && m_depth != nullptr;
}

void GpuFrameTarget::MakeTheSceneTargets()
{
    if (m_renderScale >= MaxRenderScalePercent)
    {
        return;
    }
    m_sceneArea = ScaledSize(m_area, m_renderScale);
    SDL_GPUDevice* gpu = m_device.Device();
    m_sceneColor = CreateColorTarget(gpu, m_sceneArea, m_background);
    m_sceneBackground = m_background;
    m_sceneDepth = CreateDepthTarget(gpu, m_sceneArea, m_depthFormat);
    if (!HasSceneTargets())
    {
        m_log.Error("no se pudo crear la escena de {} × {} en SDL GPU: {}; el 3D se dibuja al 100 %", m_sceneArea.width,
                    m_sceneArea.height, SDL_GetError());
        ReleaseTheSceneTargets();
        return;
    }
    m_log.Info("escala de render: {} % ({} × {} de {} × {})", m_renderScale, m_sceneArea.width, m_sceneArea.height,
               m_area.width, m_area.height);
}

void GpuFrameTarget::FollowTheSceneBackground()
{
    if (m_sceneColor == nullptr || m_sceneBackground == m_background)
    {
        return;
    }
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_ReleaseGPUTexture(gpu, std::exchange(m_sceneColor, nullptr));
    m_sceneColor = CreateColorTarget(gpu, m_sceneArea, m_background);
    m_sceneBackground = m_background;
    if (m_sceneColor == nullptr)
    {
        m_log.Error("no se pudo recrear la escena con el fondo nuevo en SDL GPU: {}; el 3D se dibuja al 100 %",
                    SDL_GetError());
        ReleaseTheSceneTargets();
    }
}

void GpuFrameTarget::ReleaseTheSceneTargets()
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

bool GpuFrameTarget::HasSceneTargets() const
{
    return m_sceneColor != nullptr && m_sceneDepth != nullptr;
}

void GpuFrameTarget::MakeTheFsr(const GpuFsrFactory& make)
{
    auto fsr = make(m_device, ColorFormat);
    if (!fsr.HasValue())
    {
        m_log.Error("no se pudo armar FSR 1: {}; la escena se estira con un filtro lineal, sin afilar", fsr.Error());
        return;
    }
    m_fsr.emplace(std::move(fsr).Value());
}

void GpuFrameTarget::MakeTheSharpeningTarget()
{
    if (!m_fsr.has_value() || m_sharpness <= MinSharpnessPercent)
    {
        return;
    }
    // Never cleared: EASU or the copy fills it whole.
    m_upscaled = CreateColorTarget(m_device.Device(), m_area, m_background);
    if (m_upscaled == nullptr)
    {
        m_log.Error("no se pudo crear la textura de RCAS de {} × {} en SDL GPU: {}; la escena no se afila",
                    m_area.width, m_area.height, SDL_GetError());
    }
}

bool GpuFrameTarget::EndsTheScene() const
{
    return HasSceneTargets() || m_upscaled != nullptr;
}

void GpuFrameTarget::DrawToTheWindow()
{
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(m_device.Device());
    if (commands == nullptr)
    {
        m_log.Error("{}", SdlFailure("pedir el command buffer del frame"));
        return;
    }
    if (auto replayed = Replay(commands); !replayed.HasValue())
    {
        m_log.Error("{}", replayed.Error());
        SDL_CancelGPUCommandBuffer(commands);
        return;
    }
    const Core::Duration waitStart = m_clock.Now();
    SDL_GPUTexture* swapchain = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, m_device.Window(), &swapchain, &width, &height))
    {
        m_log.Error("{}", SdlFailure("tomar la textura de la ventana"));
    }
    const Core::Duration waited = m_clock.Now() - waitStart;
    if (swapchain != nullptr)
    {
        Blit(commands, swapchain, width, height);
    }
    const Core::Duration submitStart = m_clock.Now();
    if (!SDL_SubmitGPUCommandBuffer(commands))
    {
        m_log.Error("{}", SdlFailure("mandar el frame"));
    }
    m_counts.presentTime += waited + (m_clock.Now() - submitStart);
}

// The whole frame onto the whole window: the same size unless the window changed during the frame.
void GpuFrameTarget::Blit(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* swapchain, std::uint32_t width,
                          std::uint32_t height) const
{
    SDL_GPUBlitInfo blit{};
    blit.source.texture = m_color;
    blit.source.w = static_cast<std::uint32_t>(m_area.width);
    blit.source.h = static_cast<std::uint32_t>(m_area.height);
    blit.destination.texture = swapchain;
    blit.destination.w = width;
    blit.destination.h = height;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(commands, &blit);
}

void GpuFrameTarget::Stretch(SDL_GPUCommandBuffer* commands) const
{
    SDL_GPUBlitInfo blit{};
    blit.source.texture = m_sceneColor;
    blit.source.w = static_cast<std::uint32_t>(m_sceneArea.width);
    blit.source.h = static_cast<std::uint32_t>(m_sceneArea.height);
    blit.destination.texture = m_color;
    blit.destination.w = static_cast<std::uint32_t>(m_area.width);
    blit.destination.h = static_cast<std::uint32_t>(m_area.height);
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(commands, &blit);
}

Core::Expected<void, std::string> GpuFrameTarget::Replay(SDL_GPUCommandBuffer* commands)
{
    auto vertices = UploadVertices(commands);
    if (!vertices.HasValue())
    {
        return Core::Unexpected(vertices.Error());
    }
    const std::optional<std::size_t> sceneEnd = m_queue.SceneEnd();
    if (m_sceneState == SceneState::Open && sceneEnd.has_value())
    {
        ReplayScaled(commands, vertices.Value(), *sceneEnd);
        return {};
    }
    if (m_sceneState == SceneState::Open)
    {
        m_sceneState = SceneState::Unscaled;
    }
    const std::span<const GpuQueuedPass> passes = m_queue.Passes();
    if (passes.empty() && !m_cleared)
    {
        RecordPass(commands, GpuQueuedPass{}, vertices.Value());
    }
    for (const GpuQueuedPass& pass : passes)
    {
        RecordPass(commands, pass, vertices.Value());
    }
    return {};
}

Core::Expected<GpuFrameTarget::VertexBindings, std::string>
GpuFrameTarget::UploadVertices(SDL_GPUCommandBuffer* commands)
{
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    if (copy == nullptr)
    {
        return Core::Unexpected(SdlFailure("empezar la copia de los vértices"));
    }
    auto sprites = m_spriteVertices.Upload(copy, m_queue.SpriteVertexBytes());
    if (!sprites.HasValue())
    {
        SDL_EndGPUCopyPass(copy);
        return Core::Unexpected(sprites.Error());
    }
    auto models = m_modelVertices.Upload(copy, m_queue.ModelVertexBytes());
    if (!models.HasValue())
    {
        SDL_EndGPUCopyPass(copy);
        return Core::Unexpected(models.Error());
    }
    auto palettes = m_paletteRows.Upload(copy, m_queue.PaletteRowBytes());
    // Last, when nothing can fail any more: the copies leave GpuSkinnedMeshes for this command buffer.
    if (palettes.HasValue())
        m_skinnedMeshes.Upload(copy);
    SDL_EndGPUCopyPass(copy);
    if (!palettes.HasValue())
    {
        return Core::Unexpected(palettes.Error());
    }
    return VertexBindings{.sprites = sprites.Value(), .models = models.Value(), .palettes = palettes.Value()};
}

void GpuFrameTarget::RecordPass(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued,
                                const VertexBindings& vertices)
{
    const PassTarget frame{
        .color = m_color, .depth = m_depth, .area = m_area, .loadColor = m_cleared, .clearDepth = !m_cleared};
    if (RecordPassInto(commands, queued, vertices, frame))
    {
        m_cleared = true;
    }
}

void GpuFrameTarget::ReplayScaled(SDL_GPUCommandBuffer* commands, const VertexBindings& vertices, std::size_t sceneEnd)
{
    const std::span<const GpuQueuedPass> passes = m_queue.Passes();
    const bool smaller = HasSceneTargets();
    const PassTarget scene =
        smaller ? PassTarget{.color = m_sceneColor, .depth = m_sceneDepth, .area = m_sceneArea, .clearDepth = true}
                : PassTarget{.color = m_color, .depth = m_depth, .area = m_area, .clearDepth = true};
    RecordPasses(commands, passes.first(sceneEnd), vertices, scene);
    FinishTheScene(commands);
    RecordPasses(
        commands, passes.subspan(sceneEnd), vertices,
        PassTarget{.color = m_color, .depth = m_depth, .area = m_area, .loadColor = true, .clearDepth = smaller});
    m_cleared = true;
    m_sceneState = SceneState::Stretched;
}

void GpuFrameTarget::FinishTheScene(SDL_GPUCommandBuffer* commands)
{
    if (!m_fsr.has_value())
    {
        Stretch(commands);
        return;
    }
    const GpuFsrImage frame{.texture = m_color, .size = m_area};
    const GpuFsrImage upscaled{.texture = m_upscaled, .size = m_area};
    const bool sharpens = m_upscaled != nullptr;
    if (HasSceneTargets())
    {
        const auto easu = m_fsr->Upscale(commands, GpuFsrImage{.texture = m_sceneColor, .size = m_sceneArea},
                                         sharpens ? upscaled : frame);
        if (!easu.HasValue())
            m_log.Error("{}", easu.Error());
    }
    else
    {
        CopyTheFrameColor(commands);
    }
    if (sharpens)
    {
        const auto rcas = m_fsr->Sharpen(commands, upscaled, frame, RcasStops(m_sharpness));
        if (!rcas.HasValue())
            m_log.Error("{}", rcas.Error());
    }
}

void GpuFrameTarget::CopyTheFrameColor(SDL_GPUCommandBuffer* commands)
{
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    if (copy == nullptr)
    {
        m_log.Error("{}", SdlFailure("empezar la copia del color para RCAS"));
        return;
    }
    SDL_GPUTextureLocation source{};
    source.texture = m_color;
    SDL_GPUTextureLocation destination{};
    destination.texture = m_upscaled;
    SDL_CopyGPUTextureToTexture(copy, &source, &destination, static_cast<std::uint32_t>(m_area.width),
                                static_cast<std::uint32_t>(m_area.height), 1, false);
    SDL_EndGPUCopyPass(copy);
}

void GpuFrameTarget::RecordPasses(SDL_GPUCommandBuffer* commands, std::span<const GpuQueuedPass> passes,
                                  const VertexBindings& vertices, PassTarget target)
{
    if (passes.empty())
    {
        RecordPassInto(commands, GpuQueuedPass{}, vertices, target);
        return;
    }
    for (const GpuQueuedPass& pass : passes)
    {
        RecordPassInto(commands, pass, vertices, target);
        target.loadColor = true;
        target.clearDepth = false;
    }
}

bool GpuFrameTarget::RecordPassInto(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued,
                                    const VertexBindings& vertices, const PassTarget& target)
{
    SDL_GPUColorTargetInfo color{};
    color.texture = target.color;
    color.clear_color = SDL_FColor{m_frameBackground.x, m_frameBackground.y, m_frameBackground.z, OpaqueAlpha};
    color.load_op = target.loadColor ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = target.depth;
    depth.clear_depth = FarDepth;
    depth.load_op = target.clearDepth || queued.clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth);
    if (pass == nullptr)
    {
        m_log.Error("{}", SdlFailure("empezar un render pass del frame"));
        return false;
    }
    PassState state{.commands = commands, .pass = pass, .vertices = vertices, .area = target.area};
    for (const GpuQueuedDraw& draw : queued.draws)
    {
        RecordDraw(draw, state);
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

// A viewport without area draws nothing, as in GL; SDL GPU does not take one.
void GpuFrameTarget::RecordDraw(const GpuQueuedDraw& draw, PassState& state)
{
    if (draw.viewport.width <= 0 || draw.viewport.height <= 0)
        return;
    SDL_GPUGraphicsPipeline* pipeline = PipelineOf(draw);
    if (pipeline == nullptr)
        return;
    if (pipeline != state.pipeline)
    {
        SDL_BindGPUGraphicsPipeline(state.pass, pipeline);
        state.pipeline = pipeline;
    }
    if (state.viewport != draw.viewport)
    {
        // The render scale's scene is smaller than the frame its viewports were given for.
        const SDL_GPUViewport viewport = state.area == m_area ? ViewportFromGl(draw.viewport, m_area.height)
                                                              : ScaledViewportFromGl(draw.viewport, m_area, state.area);
        SDL_SetGPUViewport(state.pass, &viewport);
        state.viewport = draw.viewport;
    }
    if (!BindVertices(draw, state))
        return;
    const GpuTexture* texture = draw.texture != nullptr ? draw.texture.get() : m_textures.White().get();
    if (texture != state.texture)
    {
        const SDL_GPUTextureSamplerBinding binding = texture->Binding();
        SDL_BindGPUFragmentSamplers(state.pass, FirstSlot, &binding, 1);
        state.texture = texture;
    }
    PushDrawUniforms(draw, state);
    SDL_DrawGPUPrimitives(state.pass, static_cast<std::uint32_t>(draw.vertexCount), 1,
                          static_cast<std::uint32_t>(draw.firstVertex), 0);
}

bool GpuFrameTarget::BindVertices(const GpuQueuedDraw& draw, PassState& state) const
{
    SDL_GPUBufferBinding binding = draw.kind == GpuDrawKind::Sprite ? state.vertices.sprites : state.vertices.models;
    if (draw.kind == GpuDrawKind::SkinnedModel)
        binding = SDL_GPUBufferBinding{.buffer = m_skinnedMeshes.Corners(draw.mesh), .offset = 0};
    if (binding.buffer == nullptr)
        return false;
    if (binding.buffer != state.boundVertices)
    {
        SDL_BindGPUVertexBuffers(state.pass, FirstSlot, &binding, 1);
        state.boundVertices = binding.buffer;
    }
    if (draw.kind == GpuDrawKind::SkinnedModel && !state.palettesBound)
    {
        SDL_BindGPUVertexStorageBuffers(state.pass, FirstSlot, &state.vertices.palettes.buffer, 1);
        state.palettesBound = true;
    }
    return true;
}

// A skinned draw's own uniforms change with every draw.
void GpuFrameTarget::PushDrawUniforms(const GpuQueuedDraw& draw, PassState& state) const
{
    if (state.uniforms == nullptr || !SameUniforms(*state.uniforms, draw))
    {
        if (draw.kind == GpuDrawKind::Sprite)
            PushUniforms(state.commands, draw.sprite);
        else
            PushUniforms(state.commands, draw.model);
        state.uniforms = &draw;
    }
    if (draw.kind == GpuDrawKind::SkinnedModel)
        SDL_PushGPUVertexUniformData(state.commands, SkinnedDrawSlot, &draw.skinned, sizeof(draw.skinned));
}

SDL_GPUGraphicsPipeline* GpuFrameTarget::PipelineOf(const GpuQueuedDraw& draw)
{
    if (draw.kind == GpuDrawKind::Sprite)
    {
        return m_pipelines.Sprite(draw.spriteBlend);
    }
    auto pipeline = draw.kind == GpuDrawKind::SkinnedModel ? m_pipelines.SkinnedModel(draw.modelPipeline)
                                                           : m_pipelines.Model(draw.modelPipeline);
    if (pipeline.HasValue())
    {
        return pipeline.Value();
    }
    const std::pair failed{draw.kind, draw.modelPipeline};
    if (std::ranges::find(m_failedModelPipelines, failed) == m_failedModelPipelines.end())
    {
        m_failedModelPipelines.push_back(failed);
        m_log.Error("{}", pipeline.Error());
    }
    return nullptr;
}

const GpuSkinnedMeshes& GpuFrameTarget::SkinnedMeshes() const
{
    return m_skinnedMeshes;
}

Core::Expected<std::vector<std::uint8_t>, std::string> GpuFrameTarget::ReadBack(Core::PixelSize screen)
{
    MU_PROFILE_ZONE("ReadBack");
    if (IsEmpty(screen))
    {
        return std::vector<std::uint8_t>{};
    }
    if (!HasTargets() || screen.width > m_area.width || screen.height > m_area.height)
    {
        return Core::Unexpected(std::format("no se pueden leer {} × {} de un área de dibujo de {} × {}", screen.width,
                                            screen.height, m_area.width, m_area.height));
    }
    SDL_GPUDevice* gpu = m_device.Device();
    const std::uint32_t pitch = RowPitchOf(screen);
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = pitch * static_cast<std::uint32_t>(screen.height);
    const std::unique_ptr<SDL_GPUTransferBuffer, TransferBufferRelease> download(
        SDL_CreateGPUTransferBuffer(gpu, &info), TransferBufferRelease{gpu});
    if (download == nullptr)
    {
        return Core::Unexpected(SdlFailure("crear el buffer de la lectura de la pantalla"));
    }
    if (auto sent = ReplayAndDownload(download.get(), screen, pitch); !sent.HasValue())
    {
        return Core::Unexpected(sent.Error());
    }
    const auto* rows = static_cast<const std::uint8_t*>(SDL_MapGPUTransferBuffer(gpu, download.get(), false));
    if (rows == nullptr)
    {
        return Core::Unexpected(SdlFailure("mapear la lectura de la pantalla"));
    }
    std::vector<std::uint8_t> pixels = RgbFromTheBottom(rows, pitch, screen);
    SDL_UnmapGPUTransferBuffer(gpu, download.get());
    return pixels;
}

Core::Expected<void, std::string> GpuFrameTarget::ReplayAndDownload(SDL_GPUTransferBuffer* download,
                                                                    Core::PixelSize screen, std::uint32_t pitch)
{
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(gpu);
    if (commands == nullptr)
    {
        return Core::Unexpected(SdlFailure("pedir el command buffer de la lectura de la pantalla"));
    }
    if (auto replayed = Replay(commands); !replayed.HasValue())
    {
        SDL_CancelGPUCommandBuffer(commands);
        return replayed;
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    if (copy != nullptr)
    {
        // glReadPixels' rectangle starts at the bottom left; the texture's rows start at the top.
        SDL_GPUTextureRegion source{};
        source.texture = m_color;
        source.y = static_cast<std::uint32_t>(m_area.height - screen.height);
        source.w = static_cast<std::uint32_t>(screen.width);
        source.h = static_cast<std::uint32_t>(screen.height);
        source.d = 1;
        SDL_GPUTextureTransferInfo target{};
        target.transfer_buffer = download;
        target.pixels_per_row = pitch / RgbaBytes;
        target.rows_per_layer = source.h;
        SDL_DownloadFromGPUTexture(copy, &source, &target);
        SDL_EndGPUCopyPass(copy);
    }
    const std::unique_ptr<SDL_GPUFence, FenceRelease> fence(SDL_SubmitGPUCommandBufferAndAcquireFence(commands),
                                                            FenceRelease{gpu});
    // What was replayed is in the frame's textures now: what the frame draws next goes over it.
    m_queue.Clear();
    if (copy == nullptr)
    {
        return Core::Unexpected(SdlFailure("empezar la copia de la lectura de la pantalla"));
    }
    SDL_GPUFence* submitted = fence.get();
    if (submitted == nullptr || !SDL_WaitForGPUFences(gpu, true, &submitted, 1))
    {
        return Core::Unexpected(SdlFailure("esperar la lectura de la pantalla"));
    }
    return {};
}
} // namespace Client::Render::Gpu
