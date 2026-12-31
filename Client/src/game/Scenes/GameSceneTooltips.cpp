#include "Core/Expected.h"
#include "Gui/TooltipWindows.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Ui/TooltipView.h"

#include <memory>
#include <string>
#include <utility>

// The tooltips' documents (interface step 6, family 6): opened at Enter, closed at Leave, with their port for the HUD.
// A box is shown and drawn at once, over what came before it and under what follows.
namespace Client::Scenes
{
namespace
{
Ui::TooltipPorts TooltipPortsOf(GameFrame& frame, GameGui::TooltipWindows& windows)
{
    auto show = [&frame, &windows](const Ui::TooltipView& view, const Render::CanvasTransform& on)
    {
        if (frame.canvas == nullptr)
            return;
        windows.Show(view, on);
        DrawInItsPlace(*frame.canvas, windows, on, view.source);
    };
    return Ui::TooltipPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheTooltips(GameFrame& frame)
{
    // The port captures the windows: it goes before them.
    CloseTheTooltips(frame);
    if (frame.context.gui == nullptr)
        return {};
    if (auto opened = OpenInto(frame.tooltips, frame, "las ayudas no abren"); !opened.HasValue())
        return opened;
    frame.tooltipPorts = TooltipPortsOf(frame, *frame.tooltips);
    return {};
}

void CloseTheTooltips(GameFrame& frame)
{
    frame.tooltipPorts = {};
    frame.tooltips.reset();
}
} // namespace Client::Scenes
