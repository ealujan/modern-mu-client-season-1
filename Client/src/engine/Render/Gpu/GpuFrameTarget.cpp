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
#include "Render/Gpu/GpuFrameTextures.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuPassRecorder.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuSceneEffects.h"
#include "Render/Gpu/GpuSceneScale.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuVertexRing.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/SceneEffects.h"
#include "Render/SceneLamp.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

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
// Direct3D 12 copies texture rows 256 bytes apart (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT); SDL warns on any other pitch.
constexpr std::uint32_t RowPitchAlignment = 256;
constexpr std::uint32_t RgbaBytes = 4;
constexpr std::size_t RgbBytes = 3;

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
    std::unique_ptr<GpuFrameTarget> target(new GpuFrameTarget(
        device, textures, std::move(pipelines).Value(), depthFormat, std::move(screen), clock, log,
        skinning.largestPaletteBytes,
        GpuSceneScaleOptions{
            .renderScalePercent = renderScalePercent, .sharpnessPercent = sharpnessPercent, .fsr = fsr}));
    auto text = Frame::SceneText::Create(textures, target->m_sprites, std::move(fonts), first, log);
    if (!text.HasValue())
    {
        return Core::Unexpected(text.Error());
    }
    target->m_text = std::move(text).Value();
    return target;
}

GpuFrameTarget::GpuFrameTarget(GpuDevice& device, GpuTextureTable& textures, GpuPipelines pipelines,
                               SDL_GPUTextureFormat depthFormat, std::function<Core::PixelSize()> screen,
                               Core::IClock& clock, Core::Log& log, std::size_t largestPaletteBytes,
                               const GpuSceneScaleOptions& scale)
    : m_device(device), m_textures(textures), m_pipelines(std::move(pipelines)), m_depthFormat(depthFormat),
      m_screen(std::move(screen)), m_clock(clock), m_log(log), m_failures(clock, log),
      m_spriteVertices(device.Device()), m_modelVertices(device.Device()), m_guiVertices(device.Device()),
      m_paletteRows(device.Device(), GpuRingOptions{.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                                                    .contents = "paletas de huesos",
                                                    .largestBytes = largestPaletteBytes}),
      m_skinnedMeshes(device.Device()), m_recorder(m_pipelines, textures, m_skinnedMeshes, log),
      m_scale(device, depthFormat, log, scale),
      m_spriteLookup([this](TextureSlot slot) { return FindSpriteTexture(slot); }),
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

void GpuFrameTarget::SetSceneScale(int renderScalePercent, int sharpnessPercent)
{
    m_chosenScale =
        GpuSceneScaleOptions{.renderScalePercent = renderScalePercent, .sharpnessPercent = sharpnessPercent};
}

void GpuFrameTarget::SetSceneEffects(const SceneEffects& effects)
{
    m_chosenEffects = effects;
    if (!effects.Any())
        m_effects.reset();
    if (!effects.Any() || m_effects != nullptr)
        return;
    auto made = GpuSceneEffects::Create(m_device, m_textures, m_skinnedMeshes, m_log);
    if (!made.HasValue())
    {
        m_log.Error("los efectos de la escena no se pueden dibujar: {}", made.Error());
        return;
    }
    m_effects = std::move(made).Value();
    m_log.Info("Scene effects: on");
}

Frame::SceneCanvas& GpuFrameTarget::BeginFrame(Core::Duration frameClock)
{
    const Core::PixelSize screen = m_screen();
    ++m_frame;
    m_skinnedMeshes.DropUnused(m_frame);
    m_text->FollowScreenLayout(screen);
    FollowTheDrawingArea(screen);
    FollowTheBackground();
    FollowTheSceneScale();
    m_scale.FollowTheBackground(m_background);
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
                                        .gui = m_gui,
                                        .flushSprites = [this] { FlushSprites(); },
                                        .flushModels = [this] { FlushModels(); },
                                        .flushGui = [this] { FlushGui(); },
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
    else if (IsEmpty(m_area))
    {
        m_failures.Skipped();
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
    return m_text->Measure();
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

void GpuFrameTarget::FlushGui()
{
    MU_PROFILE_ZONE("FlushGui");
    m_guiRenderer.Queue(m_queue, m_gui, m_spriteLookup, m_screen());
    m_gui.ClearCommands();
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
    const bool ends = m_scale.EndsTheScene() || (m_effects != nullptr && m_chosenEffects.Any());
    if (!ends || m_sceneState != SceneState::Open)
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
    if (area == m_area && (HasTargets() || IsEmpty(area)))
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
        m_failures.Failed(std::format("no se pudo crear el área de dibujo de {} × {} en SDL GPU: {}", area.width,
                                      area.height, SDL_GetError()));
        ReleaseTargets();
        return;
    }
    m_scale.Follow(area, m_background);
}

void GpuFrameTarget::FollowTheSceneScale()
{
    if (!m_chosenScale)
    {
        return;
    }
    // Without the frame's textures there is no area: FollowTheDrawingArea makes the scene's when it makes them.
    m_scale.Choose(m_chosenScale->renderScalePercent, m_chosenScale->sharpnessPercent,
                   HasTargets() ? m_area : Core::PixelSize{}, m_background);
    m_chosenScale.reset();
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
        m_failures.Failed(
            std::format("no se pudo recrear la textura de color con el fondo nuevo en SDL GPU: {}", SDL_GetError()));
        ReleaseTargets();
    }
}

void GpuFrameTarget::ReleaseTargets()
{
    m_scale.Release();
    SDL_GPUDevice* gpu = m_device.Device();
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

void GpuFrameTarget::DrawToTheWindow()
{
    if (auto sent = m_textures.SendPending(); !sent.HasValue())
    {
        m_failures.Failed(sent.Error());
        return;
    }
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(m_device.Device());
    if (commands == nullptr)
    {
        m_failures.Failed(SdlFailure("pedir el command buffer del frame"));
        return;
    }
    if (auto replayed = Replay(commands); !replayed.HasValue())
    {
        m_failures.Failed(replayed.Error());
        SDL_CancelGPUCommandBuffer(commands);
        return;
    }
    const Core::Duration waitStart = m_clock.Now();
    SDL_GPUTexture* swapchain = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    const bool acquired =
        SDL_WaitAndAcquireGPUSwapchainTexture(commands, m_device.Window(), &swapchain, &width, &height);
    if (!acquired)
    {
        m_failures.Failed(SdlFailure("tomar la textura de la ventana"));
    }
    const Core::Duration waited = m_clock.Now() - waitStart;
    if (swapchain != nullptr)
    {
        Blit(commands, swapchain, width, height);
    }
    const Core::Duration submitStart = m_clock.Now();
    const bool submitted = SDL_SubmitGPUCommandBuffer(commands);
    if (!submitted)
    {
        m_failures.Failed(SdlFailure("mandar el frame"));
    }
    m_counts.presentTime += waited + (m_clock.Now() - submitStart);
    if (!acquired || !submitted)
    {
        return;
    }
    if (swapchain != nullptr)
        m_failures.Drew();
    else
        m_failures.Skipped();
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

Core::Expected<GpuVertexBindings, std::string> GpuFrameTarget::UploadVertices(SDL_GPUCommandBuffer* commands)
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
    auto gui = m_guiVertices.Upload(copy, m_queue.GuiVertexBytes());
    if (!gui.HasValue())
    {
        SDL_EndGPUCopyPass(copy);
        return Core::Unexpected(gui.Error());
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
    return GpuVertexBindings{
        .sprites = sprites.Value(), .models = models.Value(), .gui = gui.Value(), .palettes = palettes.Value()};
}

void GpuFrameTarget::RecordPass(SDL_GPUCommandBuffer* commands, const GpuQueuedPass& queued,
                                const GpuVertexBindings& vertices)
{
    const GpuPassTarget frame{
        .color = m_color, .depth = m_depth, .area = m_area, .loadColor = m_cleared, .clearDepth = !m_cleared};
    if (m_recorder.Record(commands, queued, vertices, frame, m_area, m_frameBackground))
    {
        m_cleared = true;
    }
}

void GpuFrameTarget::ReplayScaled(SDL_GPUCommandBuffer* commands, const GpuVertexBindings& vertices,
                                  std::size_t sceneEnd)
{
    const std::span<const GpuQueuedPass> passes = m_queue.Passes();
    const bool apart = DrawTheEffects(commands, vertices, sceneEnd);
    const bool smaller = m_scale.IsSmaller() && !apart;
    const GpuPassTarget scene =
        smaller ? m_scale.SceneTarget()
                : GpuPassTarget{.color = m_color, .depth = m_depth, .area = m_area, .clearDepth = true};
    if (!apart)
        RecordPasses(commands, passes.first(sceneEnd), vertices, scene);
    if (m_scale.EndsTheScene() && (!apart || !m_scale.IsSmaller()))
        m_scale.Finish(commands, m_color, m_area);
    RecordPasses(
        commands, passes.subspan(sceneEnd), vertices,
        GpuPassTarget{
            .color = m_color, .depth = m_depth, .area = m_area, .loadColor = true, .clearDepth = smaller || apart});
    m_cleared = true;
    m_sceneState = SceneState::Stretched;
}

bool GpuFrameTarget::DrawTheEffects(SDL_GPUCommandBuffer* commands, const GpuVertexBindings& vertices,
                                    std::size_t sceneEnd)
{
    if (m_effects == nullptr || !m_chosenEffects.Any())
        return false;
    const GpuSceneFrame scene{.passes = std::span<const GpuQueuedPass>(m_queue.Passes()).first(sceneEnd),
                              .vertices = vertices,
                              .lamps =
                                  m_canvas ? std::span<const SceneLamp>(m_canvas->lamps) : std::span<const SceneLamp>{},
                              .mood = m_canvas ? m_canvas->mood : SceneMood{},
                              .background = m_frameBackground};
    return m_effects->Draw(commands, scene, m_chosenEffects, m_color, m_area);
}

void GpuFrameTarget::RecordPasses(SDL_GPUCommandBuffer* commands, std::span<const GpuQueuedPass> passes,
                                  const GpuVertexBindings& vertices, GpuPassTarget target)
{
    if (passes.empty())
    {
        m_recorder.Record(commands, GpuQueuedPass{}, vertices, target, m_area, m_frameBackground);
        return;
    }
    for (const GpuQueuedPass& pass : passes)
    {
        m_recorder.Record(commands, pass, vertices, target, m_area, m_frameBackground);
        target.loadColor = true;
        target.clearDepth = false;
    }
}

const GpuSkinnedMeshes& GpuFrameTarget::SkinnedMeshes() const
{
    return m_skinnedMeshes;
}

std::optional<std::string> GpuFrameTarget::Failure() const
{
    return m_failures.Lost();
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
    if (auto sent = m_textures.SendPending(); !sent.HasValue())
    {
        return sent;
    }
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
