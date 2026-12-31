#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneText.h"
#include "Render/ITextureStore.h"
#include "Render/SceneEffects.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <glm/ext/vector_float3.hpp>

#include <optional>
#include <string>
#include <vector>

// What app/ draws through: the graphics API behind the window, one implementation per API (Render/Gl for OpenGL).
namespace Client::Render
{
// What the scene's frame needs from the backend; they live as long as it does.
struct FrameDevices
{
    Frame::IFrameTarget& frame;
    const Text::ITextMeasure& textMeasure;
};

class IRenderBackend
{
public:
    virtual ~IRenderBackend() = default;

    // The lines the client prints at start, e.g. the driver's version and renderer.
    [[nodiscard]] virtual std::vector<std::string> Describe() const = 0;

    // What the window's VSync ended up as, and (VSyncNote) why it is not what was asked; empty if it is.
    [[nodiscard]] virtual Platform::VSyncMode VSync() const = 0;
    [[nodiscard]] virtual const std::string& VSyncNote() const = 0;
    // Asks for another VSync while running (the options panel's); VSync() and VSyncNote() then tell what stuck.
    virtual void SetVSync(Platform::VSyncMode vsync) = 0;
    // [Video] RenderScale and Sharpness while running (the options panel's), from the next frame. OpenGL draws the
    // scene at the window's size, unsharpened, and ignores both.
    virtual void SetSceneScale(int renderScalePercent, int sharpnessPercent) = 0;
    // [Experimental]'s effects, before the frames open or while running, from the next frame.
    virtual void SetSceneEffects(const SceneEffects& effects) = 0;
    // Whether it draws them: OpenGL does not, and ignores SetSceneEffects.
    [[nodiscard]] virtual bool DrawsSceneEffects() const = 0;

    // The drawing area follows the window.
    virtual void Resize(Core::PixelSize size) = 0;

    // The test scene: clears to a color and presents.
    virtual void PresentColor(const glm::vec3& color) = 0;

    [[nodiscard]] virtual ITextureStore& Textures() = 0;
    [[nodiscard]] virtual Frame::IScreenReader& ScreenReader() = 0;

    // Creates the frame target on the first call; a second one returns the same devices.
    [[nodiscard]] virtual Core::Expected<FrameDevices, std::string> OpenFrames(Frame::RasterizerFactory fonts) = 0;

    // The counts so far; the next ones start from zero.
    [[nodiscard]] virtual Frame::FrameCounts TakeCounts() = 0;
    // Why the frames can no longer be drawn (a lost device), once that lasts; none while they are, or may be again.
    // The client stops on it: a backend is never switched mid-game.
    [[nodiscard]] virtual std::optional<std::string> Failure() const = 0;
};
} // namespace Client::Render
