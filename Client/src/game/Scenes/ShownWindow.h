#pragma once

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"

#include <optional>

namespace Client::Scenes
{
// A window at its point of the frame: the view shown on `space` and, in a draw, its document drawn there,
// after the batch with the ported 2D before it and before what follows. Its places come back to the fill.
template <typename Windows, typename View>
auto ShowTheWindowOn(const GameFrame& frame, Windows& windows, const View& view, Render::Canvas space)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    const Render::CanvasTransform transform = Render::ScreenLayout::For(screen).Transform(space);
    const auto layout = windows.Show(view, transform);
    if (frame.canvas != nullptr)
    {
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        canvas.flushSprites();
        windows.Draw(transform, canvas.gui);
        canvas.flushGui();
    }
    return std::optional{layout};
}

// On the Right canvas, where the NPC's and the inventory's windows stand.
template <typename Windows, typename View>
auto ShowTheRightWindow(const GameFrame& frame, Windows& windows, const View& view)
{
    return ShowTheWindowOn(frame, windows, view, Render::Canvas::Right);
}
} // namespace Client::Scenes
