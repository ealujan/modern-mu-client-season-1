#pragma once

#include "Core/IClock.h"
#include "Render/Frame/SceneCanvas.h"

#include <glm/ext/vector_float3.hpp>

namespace Client::Render::Frame
{
class IFrameTarget
{
public:
    virtual ~IFrameTarget() = default;
    // The color BeginFrame clears with from now on (0x637700's glClearColor, 0x63835d..0x6384f5); black until set.
    virtual void SetBackground(const glm::vec3& color) = 0;
    // Clears the screen; the canvas, with an empty SpriteBatch, is valid until Present.
    virtual SceneCanvas& BeginFrame(Core::Duration frameClock) = 0;
    // Draws what the SpriteBatch collected and presents: the swap happens inside Render (ILoopClient.h).
    virtual void Present() = 0;
    // Ends the frame without drawing what is left or presenting it (0x6385e1 with the scene's draw at 0).
    virtual void Discard() = 0;
};
} // namespace Client::Render::Frame
