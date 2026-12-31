#include "Render/Gl/GlBackend.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gl/GlFrameTarget.h"
#include "Render/IRenderBackend.h"
#include "Render/ITextureStore.h"
#include "Render/SceneEffects.h"

#include <glm/ext/vector_float3.hpp>

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gl
{
Core::Expected<std::unique_ptr<GlBackend>, std::string> GlBackend::Create(Platform::Sdl::Window& window,
                                                                          Core::IClock& clock, Core::Log& log)
{
    const Platform::Sdl::GlFunctions* gl = window.Gl();
    if (gl == nullptr)
    {
        return Core::Unexpected<std::string>("GlBackend: la ventana no tiene OpenGL");
    }
    return std::unique_ptr<GlBackend>(new GlBackend(window, *gl, clock, log));
}

GlBackend::GlBackend(Platform::Sdl::Window& window, const Platform::Sdl::GlFunctions& gl, Core::IClock& clock,
                     Core::Log& log)
    : m_window(window), m_gl(gl), m_clock(clock), m_log(log), m_textures(gl), m_screenReader(gl)
{
}

GlBackend::~GlBackend() = default;

std::vector<std::string> GlBackend::Describe() const
{
    return {std::format("GL_VERSION:  {}", Platform::Sdl::GlString(m_gl, GL_VERSION)),
            std::format("GL_RENDERER: {}", Platform::Sdl::GlString(m_gl, GL_RENDERER))};
}

Platform::VSyncMode GlBackend::VSync() const
{
    return m_window.VSync();
}

const std::string& GlBackend::VSyncNote() const
{
    return m_window.VSyncError();
}

void GlBackend::SetVSync(Platform::VSyncMode vsync)
{
    m_window.SetVSync(vsync);
}

void GlBackend::SetSceneScale(int /*renderScalePercent*/, int /*sharpnessPercent*/) {}

void GlBackend::SetSceneEffects(const SceneEffects& /*effects*/) {}

bool GlBackend::DrawsSceneEffects() const
{
    return false;
}

void GlBackend::Resize(Core::PixelSize size)
{
    m_gl.viewport(0, 0, size.width, size.height);
}

void GlBackend::PresentColor(const glm::vec3& color)
{
    m_gl.clearColor(color.r, color.g, color.b, 1.0f);
    m_gl.clear(GL_COLOR_BUFFER_BIT);
    m_window.Swap();
}

ITextureStore& GlBackend::Textures()
{
    return m_textures;
}

Frame::IScreenReader& GlBackend::ScreenReader()
{
    return m_screenReader;
}

Core::Expected<FrameDevices, std::string> GlBackend::OpenFrames(Frame::RasterizerFactory fonts)
{
    if (!m_frame)
    {
        const auto swap = [this]
        {
            const Core::Duration start = m_clock.Now();
            m_window.Swap();
            m_presentTime += m_clock.Now() - start;
        };
        auto created = GlFrameTarget::Create(
            m_gl, m_textures, std::move(fonts), [this] { return m_window.PixelSize(); }, swap, m_log);
        if (!created.HasValue())
        {
            return Core::Unexpected<std::string>(created.Error());
        }
        m_frame = std::move(created).Value();
    }
    return FrameDevices{.frame = *m_frame, .textMeasure = m_frame->TextMeasure()};
}

Frame::FrameCounts GlBackend::TakeCounts()
{
    Frame::FrameCounts counts = m_frame ? m_frame->TakeCounts() : Frame::FrameCounts{};
    counts.presentTime = std::exchange(m_presentTime, Core::Duration::zero());
    return counts;
}

std::optional<std::string> GlBackend::Failure() const
{
    return std::nullopt;
}
} // namespace Client::Render::Gl
