#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Ui/WindowZones.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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

// A family's document, `which` of them if it has several, drawn over what came before it and under what follows.
template <typename Windows, typename... Which>
void DrawInItsPlace(Render::Frame::SceneCanvas& canvas, Windows& windows, const Render::CanvasTransform& on,
                    Which... which)
{
    canvas.flushSprites();
    windows.Draw(which..., on, canvas.gui);
    canvas.flushGui();
}

// The same for a port that a step calls too: only a draw draws.
template <typename Windows, typename... Which>
void DrawTheDocument(const GameFrame& frame, Windows& windows, const Render::CanvasTransform& on, Which... which)
{
    if (frame.canvas != nullptr)
        DrawInItsPlace(*frame.canvas, windows, on, which...);
}

// A window at its point of the frame: the view shown on `space` and, in a draw, its document drawn there, over what
// came before it and under what follows. Its places come back to the fill.
template <typename Windows, typename View>
auto ShowTheWindowOn(const GameFrame& frame, Windows& windows, const View& view, Render::Canvas space)
{
    const Render::CanvasTransform transform = CanvasOf(frame, space);
    const auto layout = windows.Show(view, transform);
    DrawTheDocument(frame, windows, transform);
    return std::optional{layout};
}

// On the Right canvas, where the NPC's and the inventory's windows stand.
template <typename Windows, typename View>
auto ShowTheRightWindow(const GameFrame& frame, Windows& windows, const View& view)
{
    return ShowTheWindowOn(frame, windows, view, Render::Canvas::Right);
}

// The zones of each layer's document, for the game to read from its first draw after it opens; none without `windows`.
template <typename Layer, typename Windows, std::size_t Count>
void SetTheZones(std::array<Ui::OpenWindowZones, Count>& zones, const Windows* windows)
{
    for (std::size_t layer = 0; layer < Count; ++layer)
    {
        Ui::WindowZones read;
        if (windows != nullptr)
        {
            read = [windows, layer](std::string_view zone, int index)
            { return windows->Zone(static_cast<Layer>(layer), zone, index); };
        }
        zones[layer].Set(std::move(read));
    }
}

// A family's documents open on the frame's host, in `windows`, or `refusal` and why. `rest` is what else its Open
// takes.
template <typename Windows, typename... Rest>
[[nodiscard]] Core::Expected<void, std::string> OpenInto(std::unique_ptr<Windows>& windows, const GameFrame& frame,
                                                         std::string_view refusal, Rest&... rest)
{
    auto opened = Windows::Open(*frame.context.gui, rest...);
    if (!opened.HasValue())
        return Core::Unexpected(std::format("{}: {}", refusal, opened.Error()));
    windows = std::move(opened).Value();
    return {};
}
} // namespace Client::Scenes
