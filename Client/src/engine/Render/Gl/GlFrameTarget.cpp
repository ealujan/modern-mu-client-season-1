#include "Render/Gl/GlFrameTarget.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Diagnostics/Profiler.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlBonePalettes.h"
#include "Render/Gl/GlGuiRenderer.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/GlSkinnedMeshes.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace Client::Render::Gl
{
Core::Expected<std::unique_ptr<GlFrameTarget>, std::string>
GlFrameTarget::Create(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, Frame::RasterizerFactory fonts,
                      std::function<Core::PixelSize()> screen, std::function<void()> present, Core::Log& log,
                      const GlSkinningOptions& skinning)
{
    auto renderer = GlSpriteRenderer::Create(gl);
    if (!renderer.HasValue())
    {
        return Core::Unexpected(renderer.Error());
    }
    auto gui = GlGuiRenderer::Create(gl);
    if (!gui.HasValue())
    {
        return Core::Unexpected(gui.Error());
    }
    auto models = GlModelRenderer::Create(gl, skinning.makeProgram);
    if (!models.HasValue())
    {
        return Core::Unexpected(models.Error());
    }
    if (!models.Value().CanSkin())
        log.Warning("OpenGL dibuja los modelos animados expandidos en la CPU: {}",
                    models.Value().SkinnedProgramError());
    const Core::PixelSize first = screen();
    // The constructor is private: make_unique cannot reach it.
    std::unique_ptr<GlFrameTarget> target(
        new GlFrameTarget(gl, textures, std::move(renderer).Value(), std::move(gui).Value(), std::move(models).Value(),
                          std::move(screen), std::move(present), log, skinning.largestPaletteBytes));
    auto text = Frame::SceneText::Create(textures, target->m_sprites, std::move(fonts), first, log);
    if (!text.HasValue())
    {
        return Core::Unexpected(text.Error());
    }
    target->m_text = std::move(text).Value();
    return target;
}

GlFrameTarget::GlFrameTarget(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, GlSpriteRenderer renderer,
                             GlGuiRenderer gui, GlModelRenderer models, std::function<Core::PixelSize()> screen,
                             std::function<void()> present, Core::Log& log, std::size_t largestPaletteBytes)
    : m_gl(&gl), m_textures(textures), m_renderer(std::move(renderer)), m_guiRenderer(std::move(gui)),
      m_modelRenderer(std::move(models)), m_skinnedMeshes(gl), m_palettes(gl, largestPaletteBytes),
      m_screen(std::move(screen)), m_present(std::move(present)), m_log(log)
{
}

GlFrameTarget::~GlFrameTarget()
{
    if (m_gpuQueriesCreated)
    {
        m_gl->deleteQueries(static_cast<GLsizei>(m_gpuQueries.size()), m_gpuQueries.data());
    }
}

void GlFrameTarget::SetBackground(const glm::vec3& color)
{
    m_background = color;
}

Frame::SceneCanvas& GlFrameTarget::BeginFrame(Core::Duration frameClock)
{
    // A frame that never reached Present or Discard is dropped, not left open.
    EndGpuQuery(false);
    BeginGpuQuery();
    ++m_frame;
    m_skinnedMeshes.DropUnused(m_frame);
    const Core::PixelSize screen = m_screen();
    m_text->FollowScreenLayout(screen);
    m_gl->clearColor(m_background.x, m_background.y, m_background.z, 1.0f);
    // The depth glClear honors the mask, which the previous frame's additive blend may have left off. In the original
    // the first pass of 0x637700, 0x620db0(0, 0, 640, 480), turns it on; it runs before the glClear and draws nothing
    // (06 § Cámara, both traces).
    m_gl->depthMask(GL_TRUE);
    m_gl->clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    m_sprites.Begin(screen);
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.emplace(Frame::SceneCanvas{.sprites = m_sprites,
                                        .text = m_text->Drawer(),
                                        .measure = m_text->GameMeasure(),
                                        .world = m_world,
                                        .models = m_models,
                                        .gui = m_gui,
                                        .flushSprites = [this] { FlushSprites(); },
                                        .flushModels = [this] { FlushModels(); },
                                        .flushGui = [this] { FlushGui(); },
                                        .endScene = [] {},
                                        .screen = screen,
                                        .frameClock = frameClock});
    return *m_canvas;
}

// Leftovers of a 3D pass without its end are drawn before the 2D, which goes on top.
void GlFrameTarget::Present()
{
    MU_PROFILE_ZONE("Present");
    FlushModels();
    FlushSprites();
    // Before the swap: the time of the frame's GL commands, not the wait for the display.
    EndGpuQuery(true);
    m_present();
    ++m_counts.frames;
    CollectGpuQueries();
    if constexpr (Diagnostics::ProfilerEnabled)
    {
        MU_PROFILE_PLOT("model vertices",
                        static_cast<std::int64_t>(m_counts.modelVertices - m_presented.modelVertices));
        MU_PROFILE_PLOT("model draws", static_cast<std::int64_t>(m_counts.modelDraws - m_presented.modelDraws));
        MU_PROFILE_PLOT("sprite vertices",
                        static_cast<std::int64_t>(m_counts.spriteVertices - m_presented.spriteVertices));
        MU_PROFILE_PLOT("sprite draws", static_cast<std::int64_t>(m_counts.spriteDraws - m_presented.spriteDraws));
        m_presented = m_counts;
    }
}

void GlFrameTarget::Discard()
{
    EndGpuQuery(false);
    m_sprites.Begin(m_sprites.PixelScreen());
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.reset();
}

const Render::Text::ITextMeasure& GlFrameTarget::TextMeasure() const
{
    return m_text->GameMeasure();
}

Frame::FrameCounts GlFrameTarget::TakeCounts()
{
    m_presented = Frame::FrameCounts{};
    return std::exchange(m_counts, Frame::FrameCounts{});
}

const GlSkinnedMeshes& GlFrameTarget::SkinnedMeshes() const
{
    return m_skinnedMeshes;
}

void GlFrameTarget::BeginGpuQuery()
{
    if (!m_gpuQueriesCreated)
    {
        m_gl->genQueries(static_cast<GLsizei>(m_gpuQueries.size()), m_gpuQueries.data());
        m_gpuQueriesCreated = true;
    }
    // The slot's query from GpuQueryRingSize frames ago has not finished: the frame goes untimed rather than waiting
    // for it or overwriting it.
    if (m_gpuQueryPending[m_gpuQuerySlot])
    {
        return;
    }
    m_gl->beginQuery(GL_TIME_ELAPSED, m_gpuQueries[m_gpuQuerySlot]);
    m_gpuQueryOpen = true;
}

void GlFrameTarget::EndGpuQuery(bool keep)
{
    if (!m_gpuQueryOpen)
    {
        return;
    }
    m_gl->endQuery(GL_TIME_ELAPSED);
    m_gpuQueryOpen = false;
    if (keep)
    {
        m_gpuQueryPending[m_gpuQuerySlot] = true;
        m_gpuQuerySlot = (m_gpuQuerySlot + 1) % GpuQueryRingSize;
    }
}

void GlFrameTarget::CollectGpuQueries()
{
    for (std::size_t slot = 0; slot < GpuQueryRingSize; ++slot)
    {
        if (!m_gpuQueryPending[slot])
        {
            continue;
        }
        GLint available = GL_FALSE;
        m_gl->getQueryObjectiv(m_gpuQueries[slot], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available != GL_TRUE)
        {
            continue;
        }
        GLuint64 nanoseconds = 0;
        m_gl->getQueryObjectui64v(m_gpuQueries[slot], GL_QUERY_RESULT, &nanoseconds);
        m_gpuQueryPending[slot] = false;
        const Core::Duration time{static_cast<Core::Duration::rep>(nanoseconds)};
        m_counts.gpuTime += time;
        ++m_counts.gpuTimedFrames;
        if constexpr (Diagnostics::ProfilerEnabled)
        {
            // The parentheses keep the template's comma inside one macro argument.
            MU_PROFILE_PLOT("gpu ms", (std::chrono::duration<double, std::milli>(time).count()));
        }
    }
}

void GlFrameTarget::FlushSprites()
{
    MU_PROFILE_ZONE("FlushSprites");
    if (!m_sprites.Vertices().empty())
    {
        m_renderer.Draw(m_sprites, m_textures, m_log);
        ++m_counts.spriteFlushes;
        m_counts.spriteVertices += m_sprites.Vertices().size();
        m_counts.spriteDraws += m_sprites.Commands().size();
    }
    m_sprites.Restart();
}

// Without the skinned program, which Create logged, every flush expands its skinned draws.
const ModelBatch& GlFrameTarget::ModelsToDraw()
{
    if (m_models.SkinnedDrawCount() == 0)
        return m_models;
    if (m_modelRenderer.CanSkin())
    {
        auto prepared = PrepareSkinning();
        if (prepared.HasValue())
            return m_models;
        if (!std::exchange(m_expandedOnTheCpu, true))
            m_log.Warning("los modelos animados que no entran en OpenGL se dibujan expandidos en la CPU: {}",
                          prepared.Error());
    }
    ExpandSkinnedDraws(m_models, m_expandedModels);
    return m_expandedModels;
}

Core::Expected<void, std::string> GlFrameTarget::PrepareSkinning()
{
    if (auto sent = m_palettes.Upload(m_models.PaletteBones()); !sent.HasValue())
        return sent;
    return m_skinnedMeshes.Prepare(m_models, m_frame);
}

void GlFrameTarget::FlushGui()
{
    m_guiRenderer.Draw(m_gui, m_textures, m_screen());
    m_gui.ClearCommands();
}

void GlFrameTarget::FlushModels()
{
    MU_PROFILE_ZONE("FlushModels");
    if (m_models.InitializesMaterial() || !m_models.Commands().empty())
    {
        const ModelBatch& drawn = ModelsToDraw();
        m_modelRenderer.Draw(drawn, m_textures, m_skinnedMeshes, m_palettes, m_log);
        ++m_counts.modelFlushes;
        m_counts.modelVertices += drawn.Vertices().size();
        m_counts.modelDraws += static_cast<std::uint64_t>(
            std::ranges::count(drawn.Commands(), ModelStateOperation::Draw, &ModelDrawCommand::operation));
        m_counts.skinnedDraws += m_models.SkinnedDrawCount();
        m_counts.paletteBytes += m_models.PaletteBones().size_bytes();
    }
    const auto state = m_models.State();
    m_models.Begin(m_models.Pass(), false);
    m_models.SetState(state);
}
} // namespace Client::Render::Gl
