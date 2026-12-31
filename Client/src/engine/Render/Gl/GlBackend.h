#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gl/GlFrameTarget.h"
#include "Render/Gl/GlScreenReader.h"
#include "Render/Gl/TextureTable.h"
#include "Render/IRenderBackend.h"
#include "Render/ITextureStore.h"
#include "Render/SceneEffects.h"

#include <glm/ext/vector_float3.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

// The window's OpenGL context as a render backend: the texture table, the frame target and the screen reader, with the
// swap timed. The window and the clock must outlive it.
namespace Client::Render::Gl
{
class OPENGL_API GlBackend final : public IRenderBackend
{
public:
    // Fails, naming it, for a window without OpenGL.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GlBackend>, std::string>
    Create(Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log);

    GlBackend(const GlBackend&) = delete;
    GlBackend& operator=(const GlBackend&) = delete;
    GlBackend(GlBackend&&) = delete;
    GlBackend& operator=(GlBackend&&) = delete;
    ~GlBackend() override;

    [[nodiscard]] std::vector<std::string> Describe() const override;
    [[nodiscard]] Platform::VSyncMode VSync() const override;
    [[nodiscard]] const std::string& VSyncNote() const override;
    void SetVSync(Platform::VSyncMode vsync) override;
    void SetSceneScale(int renderScalePercent, int sharpnessPercent) override;
    void SetSceneEffects(const SceneEffects& effects) override;
    [[nodiscard]] bool DrawsSceneEffects() const override;
    void Resize(Core::PixelSize size) override;
    void PresentColor(const glm::vec3& color) override;
    [[nodiscard]] ITextureStore& Textures() override;
    [[nodiscard]] Frame::IScreenReader& ScreenReader() override;
    [[nodiscard]] Core::Expected<FrameDevices, std::string> OpenFrames(Frame::RasterizerFactory fonts) override;
    [[nodiscard]] Frame::FrameCounts TakeCounts() override;
    // None: OpenGL's errors are its frame target's to log.
    [[nodiscard]] std::optional<std::string> Failure() const override;

private:
    GlBackend(Platform::Sdl::Window& window, const Platform::Sdl::GlFunctions& gl, Core::IClock& clock, Core::Log& log);

    Platform::Sdl::Window& m_window;
    const Platform::Sdl::GlFunctions& m_gl;
    Core::IClock& m_clock;
    Core::Log& m_log;
    // The table outlives the frame target, which holds it.
    TextureTable m_textures;
    GlScreenReader m_screenReader;
    std::unique_ptr<GlFrameTarget> m_frame;
    Core::Duration m_presentTime{};
};
} // namespace Client::Render::Gl
