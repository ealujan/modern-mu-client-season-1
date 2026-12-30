#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlBonePalettes.h"
#include "Render/Gl/GlGuiRenderer.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/GlSkinnedMeshes.h"
#include "Render/Gl/GlSkinnedModelProgram.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Frame/FrameCounts.h"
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
// A skinned draw is skinned in SkinnedModelVertexShader (Shaders.h): its mesh's corners stay in a VBO (GlSkinnedMeshes)
// and each flush sends its bone palettes (GlBonePalettes). A flush whose meshes or palettes GL does not take draws its
// skinned draws from their CPU expansion (Render::ExpandSkinnedDraws), whole, and says so once in the log. Without the
// skinned program every flush does, which Create logs once.
namespace Client::Render::Gl
{
// What a GlFrameTarget's skinned draws may use; the defaults are the game's. A test gives less, to see the CPU
// expansion drawn instead.
struct GlSkinningOptions
{
    // The most bytes of bone palettes a flush sends.
    std::size_t largestPaletteBytes = AnyPaletteBytes;
    GlSkinnedProgramMaker makeProgram = GlSkinnedModelProgram::Create;
};

class OPENGL_API GlFrameTarget final : public Frame::IFrameTarget
{
public:
    // The table and the log must outlive it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GlFrameTarget>, std::string>
    Create(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, Frame::RasterizerFactory fonts,
           std::function<Core::PixelSize()> screen, std::function<void()> present, Core::Log& log,
           const GlSkinningOptions& skinning = {});

    GlFrameTarget(const GlFrameTarget&) = delete;
    GlFrameTarget& operator=(const GlFrameTarget&) = delete;
    GlFrameTarget(GlFrameTarget&&) = delete;
    GlFrameTarget& operator=(GlFrameTarget&&) = delete;
    ~GlFrameTarget() override;

    void SetBackground(const glm::vec3& color) override;
    Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override;
    void Present() override;
    void Discard() override;

    // The text DC's GetTextExtentPointA outside drawing (the step and the network): SceneText's for the game's texts,
    // with the last frame's fonts. Lives as long as the frame target.
    [[nodiscard]] const Render::Text::ITextMeasure& TextMeasure() const;

    // The counts so far; the next ones start from zero.
    [[nodiscard]] Frame::FrameCounts TakeCounts();

    // The skinned meshes' corners it keeps in VBOs.
    [[nodiscard]] const GlSkinnedMeshes& SkinnedMeshes() const;

private:
    GlFrameTarget(const Platform::Sdl::GlFunctions& gl, TextureTable& textures, GlSpriteRenderer renderer,
                  GlGuiRenderer gui, GlModelRenderer models, std::function<Core::PixelSize()> screen,
                  std::function<void()> present, Core::Log& log, std::size_t largestPaletteBytes);

    // Draws the batch to the framebuffer and empties it, keeping its state.
    void FlushSprites();
    // Draws the 3D pass batch to the framebuffer and empties it, keeping the same pass.
    void FlushModels();
    // Draws the GUI's commands at the window's size and clears them (the meshes stay).
    void FlushGui();
    // m_models itself, or its expansion if it holds skinned draws that PrepareSkinning cannot put in GL.
    [[nodiscard]] const ModelBatch& ModelsToDraw();
    // m_models' palettes in their texture, then its skinned meshes in their VBOs.
    Core::Expected<void, std::string> PrepareSkinning();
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
    GlGuiRenderer m_guiRenderer;
    GlModelRenderer m_modelRenderer;
    GlSkinnedMeshes m_skinnedMeshes;
    GlBonePalettes m_palettes;
    // The frames begun so far, which tell GlSkinnedMeshes when a mesh was last drawn.
    std::uint64_t m_frame = 0;
    // Whether a flush already had to expand its skinned draws on the CPU, which is logged once.
    bool m_expandedOnTheCpu = false;
    std::function<Core::PixelSize()> m_screen;
    std::function<void()> m_present;
    glm::vec3 m_background{0.0f, 0.0f, 0.0f};
    Core::Log& m_log;
    SpriteBatch m_sprites;
    ModelBatch m_models;
    GuiDrawList m_gui;
    // m_models with its skinned draws expanded into triangles, reused from frame to frame.
    ModelBatch m_expandedModels;
    // After the batch, which its drawer holds. Not before the table, which belongs to main.cpp.
    std::unique_ptr<Frame::SceneText> m_text;
    Frame::EmptyWorldView m_world;
    std::optional<Frame::SceneCanvas> m_canvas;
    Frame::FrameCounts m_counts;
    // m_counts at the last Present, kept only in a MURET_PROFILER build: what the profiler plots for a frame is the
    // difference.
    Frame::FrameCounts m_presented;
    std::array<GLuint, GpuQueryRingSize> m_gpuQueries{};
    // The slots whose query has ended and was not read yet.
    std::array<bool, GpuQueryRingSize> m_gpuQueryPending{};
    // The slot of the next query, and whether it is open (between BeginFrame and Present or Discard).
    std::size_t m_gpuQuerySlot = 0;
    bool m_gpuQueryOpen = false;
    bool m_gpuQueriesCreated = false;
};
} // namespace Client::Render::Gl
