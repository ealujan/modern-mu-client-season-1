#include "Core/Expected.h"
#include "Gui/GridNumbersWindows.h"
#include "Hud/GridNumbersView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>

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
    const Render::CanvasTransform right = CanvasOf(frame, Render::Canvas::Right);
    windows.Show(view, right);
    DrawInItsPlace(*frame.canvas, windows, right);
}
} // namespace

Core::Expected<void, std::string> OpenTheGridNumbers(GameFrame& frame)
{
    // The port lives in the world, which outlives the frame: clear it before the window it captures goes.
    CloseTheGridNumbers(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.gridNumbers, frame, "los numeros de las grillas no abren"); !opened.HasValue())
        return opened;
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
