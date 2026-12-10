#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IWorldView.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

// BeginFrame clears to the background (black until SetBackground, like the login's glClearColor(0, 0, 0, 1)), with
// 0x65f200's color and depth glClear.
// Needs a live context and leaves no GL errors: the texture table uploads with a clean glGetError.
namespace Client::Render::Gl
{
// What the frames sent to GL since the last TakeCounts (--stats): the presented frames and each kind of batch's
// flushes, vertices and draws, and the GPU's time of the frames whose timer query has come back.
struct GlFrameCounts
{
    std::uint64_t frames = 0;
    std::uint64_t modelFlushes = 0;
    std::uint64_t modelVertices = 0;
    std::uint64_t modelDraws = 0;
    std::uint64_t spriteFlushes = 0;
    std::uint64_t spriteVertices = 0;
    std::uint64_t spriteDraws = 0;
    // GL_TIME_ELAPSED from BeginFrame to Present, summed over the frames that were timed: a frame's result comes up to
    // GpuQueryRingSize - 1 frames late, and a frame whose query was still busy is not timed.
    Core::Duration gpuTime{};
    std::uint64_t gpuTimedFrames = 0;
};

class OPENGL_API GlFrameTarget final : public Frame::IFrameTarget
{
public:
    // The table and the log must outlive it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GlFrameTarget>, std::string>
    Create(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, Frame::RasterizerFactory fonts,
           std::function<Core::PixelSize()> screen, std::function<void()> present, Core::Log& log);

    GlFrameTarget(const GlFrameTarget&) = delete;
    GlFrameTarget& operator=(const GlFrameTarget&) = delete;
    GlFrameTarget(GlFrameTarget&&) = delete;
    GlFrameTarget& operator=(GlFrameTarget&&) = delete;
    ~GlFrameTarget() override;

    void SetBackground(const glm::vec3& color) override;
    Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override;
    void Present() override;
    void Discard() override;

    // The text DC's GetTextExtentPointA outside drawing (the step and the network): SceneText's, with the last frame's
    // fonts. Lives as long as the frame target.
    [[nodiscard]] const Render::Text::ITextMeasure& TextMeasure() const;

    // The counts so far; the next ones start from zero.
    [[nodiscard]] GlFrameCounts TakeCounts();

private:
    GlFrameTarget(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, GlSpriteRenderer renderer,
                  GlModelRenderer models, std::function<Core::PixelSize()> screen, std::function<void()> present,
                  Core::Log& log);

    // Draws the batch to the framebuffer and empties it, keeping its state.
    void FlushSprites();
    // Draws the 3D pass batch to the framebuffer and empties it, keeping the same pass.
    void FlushModels();
    // Starts the GL_TIME_ELAPSED query of the frame, creating the ring on first use; skips the frame while its slot's
    // last query is unread.
    void BeginGpuQuery();
    // Ends the open query, if any. Keeps it to be read when `keep`; a dropped one is never read, so its slot is free.
    void EndGpuQuery(bool keep);
    // Adds the finished queries to the counts, without waiting for the unfinished ones.
    void CollectGpuQueries();

    // The queries in flight at once: the GPU runs a few frames behind the CPU.
    static constexpr std::size_t GpuQueryRingSize = 4;

    const Platform::Sdl::GlFunctions* m_gl;
    TextureTable& m_textures;
    GlSpriteRenderer m_renderer;
    GlModelRenderer m_modelRenderer;
    std::function<Core::PixelSize()> m_screen;
    std::function<void()> m_present;
    glm::vec3 m_background{0.0f, 0.0f, 0.0f};
    Core::Log& m_log;
    SpriteBatch m_sprites;
    ModelBatch m_models;
    // After the batch, which its drawer holds. Not before the table, which belongs to main.cpp.
    std::unique_ptr<Frame::SceneText> m_text;
    Frame::EmptyWorldView m_world;
    std::optional<Frame::SceneCanvas> m_canvas;
    GlFrameCounts m_counts;
    // m_counts at the last Present, kept only in a MURET_PROFILER build: what the profiler plots for a frame is the
    // difference.
    GlFrameCounts m_presented;
    std::array<GLuint, GpuQueryRingSize> m_gpuQueries{};
    // The slots whose query has ended and was not read yet.
    std::array<bool, GpuQueryRingSize> m_gpuQueryPending{};
    // The slot of the next query, and whether it is open (between BeginFrame and Present or Discard).
    std::size_t m_gpuQuerySlot = 0;
    bool m_gpuQueryOpen = false;
    bool m_gpuQueriesCreated = false;
};
} // namespace Client::Render::Gl
