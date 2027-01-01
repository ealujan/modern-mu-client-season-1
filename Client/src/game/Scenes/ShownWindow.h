#pragma once

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"

#include <optional>

namespace Client::Scenes
{
// `space` of the drawn screen in a draw, and of the last drawn one in a step (GameFrame::screen, the 640 x 480
// reference before the first draw), at the interface size now.
[[nodiscard]] inline Render::CanvasTransform CanvasOf(const GameFrame& frame, Render::Canvas space)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    return Render::ScreenLayout::For(screen).Transform(space);
}

// What a document put in the GUI's list, drawn after the batch before it. Nothing leaves the batch in one piece.
inline void FlushWhatItDrew(Render::Frame::SceneCanvas& canvas)
{
    if (canvas.gui.Commands().empty())
        return;
    canvas.flushSprites();
    canvas.flushGui();
}

// A window at its point of the frame: the view shown on `space` and, in a draw, its document drawn there, over what
// came before it and under what follows. Its places come back to the fill.
template <typename Windows, typename View>
auto ShowTheWindowOn(const GameFrame& frame, Windows& windows, const View& view, Render::Canvas space)
{
    const Render::CanvasTransform transform = CanvasOf(frame, space);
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
