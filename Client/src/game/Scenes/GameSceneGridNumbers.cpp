#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/GridNumbersWindows.h"
#include "Hud/GridNumbersView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// The numbers at their point of the frame: in a draw, the view shown and drawn on the Right canvas, over what came
// before it and under what follows. The document has no zone, so a step has nothing to ask it.
void ShowTheGridNumbers(const GameFrame& frame, GameGui::GridNumbersWindows& windows, const Hud::GridNumbersView& view)
{
    if (frame.canvas == nullptr || view.numbers.empty())
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Render::CanvasTransform right = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Right);
    windows.Show(view, right);
    canvas.flushSprites();
    windows.Draw(right, canvas.gui);
    canvas.flushGui();
}
} // namespace

Core::Expected<void, std::string> OpenTheGridNumbers(GameFrame& frame)
{
    // The port lives in the world, which outlives the frame: clear it before the window it captures goes.
    CloseTheGridNumbers(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::GridNumbersWindows::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("los numeros de las grillas no abren: " + opened.Error());
    frame.gridNumbers = std::move(opened).Value();
    GameGui::GridNumbersWindows& windows = *frame.gridNumbers;
    frame.context.world->States().gridNumbersPorts.show = [&frame, &windows](const Hud::GridNumbersView& view)
    { ShowTheGridNumbers(frame, windows, view); };
    return {};
}

void CloseTheGridNumbers(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().gridNumbersPorts = {};
    frame.gridNumbers.reset();
}
} // namespace Client::Scenes
