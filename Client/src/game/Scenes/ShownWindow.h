#pragma once

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"

#include <optional>

namespace Client::Scenes
{
// A window at its point of the frame: the view shown on the Right canvas and, in a draw, its document drawn there,
// after the batch with the ported 2D before it and before what follows. Its places come back to the fill.
template <typename Windows, typename View>
auto ShowTheRightWindow(const GameFrame& frame, Windows& windows, const View& view)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    const auto layout = windows.Show(view, right);
    if (frame.canvas != nullptr)
    {
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        canvas.flushSprites();
        windows.Draw(right, canvas.gui);
        canvas.flushGui();
    }
    return std::optional{layout};
}
} // namespace Client::Scenes
