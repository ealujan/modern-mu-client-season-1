#include "Render/Gl/GlFrameTarget.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Diagnostics/Profiler.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace Client::Render::Gl
{
Core::Expected<std::unique_ptr<GlFrameTarget>, std::string>
GlFrameTarget::Create(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, Frame::RasterizerFactory fonts,
                      std::function<Core::PixelSize()> screen, std::function<void()> present, Core::Log& log)
{
    auto renderer = GlSpriteRenderer::Create(gl);
    if (!renderer.HasValue())
    {
        return Core::Unexpected(renderer.Error());
    }
    auto models = GlModelRenderer::Create(gl);
    if (!models.HasValue())
    {
        return Core::Unexpected(models.Error());
    }
    const Core::PixelSize first = screen();
    // The constructor is private: make_unique cannot reach it.
    std::unique_ptr<GlFrameTarget> target(new GlFrameTarget(gl, textures, std::move(renderer).Value(),
                                                            std::move(models).Value(), std::move(screen),
                                                            std::move(present), log));
    auto text = Frame::SceneText::Create(textures, target->m_sprites, std::move(fonts), first, log);
    if (!text.HasValue())
    {
        return Core::Unexpected(text.Error());
    }
    target->m_text = std::move(text).Value();
    return target;
}

GlFrameTarget::GlFrameTarget(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, GlSpriteRenderer renderer,
                             GlModelRenderer models, std::function<Core::PixelSize()> screen,
                             std::function<void()> present, Core::Log& log)
    : m_gl(&gl), m_textures(textures), m_renderer(std::move(renderer)), m_modelRenderer(std::move(models)),
      m_screen(std::move(screen)), m_present(std::move(present)), m_log(log)
{
}

void GlFrameTarget::SetBackground(const glm::vec3& color)
{
    m_background = color;
}

Frame::SceneCanvas& GlFrameTarget::BeginFrame(Core::Duration frameClock)
{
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
                                        .world = m_world,
                                        .models = m_models,
                                        .flushSprites = [this] { FlushSprites(); },
                                        .flushModels = [this] { FlushModels(); },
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
    m_present();
    ++m_counts.frames;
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
    m_sprites.Begin(m_sprites.PixelScreen());
    m_models.Begin(Render::Pass3D{}, false);
    m_canvas.reset();
}

const Render::Text::ITextMeasure& GlFrameTarget::TextMeasure() const
{
    return m_text->Drawer();
}

GlFrameCounts GlFrameTarget::TakeCounts()
{
    m_presented = GlFrameCounts{};
    return std::exchange(m_counts, GlFrameCounts{});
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

void GlFrameTarget::FlushModels()
{
    MU_PROFILE_ZONE("FlushModels");
    if (m_models.InitializesMaterial() || !m_models.Commands().empty())
    {
        m_modelRenderer.Draw(m_models, m_textures, m_log);
        ++m_counts.modelFlushes;
        m_counts.modelVertices += m_models.Vertices().size();
        m_counts.modelDraws += static_cast<std::uint64_t>(
            std::ranges::count(m_models.Commands(), ModelStateOperation::Draw, &ModelDrawCommand::operation));
    }
    const auto state = m_models.State();
    m_models.Begin(m_models.Pass(), false);
    m_models.SetState(state);
}
} // namespace Client::Render::Gl
