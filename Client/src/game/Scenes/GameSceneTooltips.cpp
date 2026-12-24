#include "Core/Expected.h"
#include "Gui/TooltipWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Ui/TooltipView.h"

#include <array>
#include <memory>
#include <span>
#include <string>
#include <utility>

// The tooltips' documents (interface step 6, family 6): opened at Enter, closed at Leave, with their port for the HUD.
// A box is shown and drawn at once, after the batch with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
// The documents a caller of 0x5af090 has moved to. Each family's lane adds its own; the port takes no other box.
constexpr std::array<GameGui::TooltipDocument, 2> ShownTooltips{GameGui::TooltipDocument::Skill,
                                                                GameGui::TooltipDocument::Set};

Ui::TooltipPorts TooltipPortsOf(GameFrame& frame, GameGui::TooltipWindows& windows)
{
    auto show = [&frame, &windows](const Ui::TooltipView& view, const Render::CanvasTransform& on)
    {
        if (frame.canvas == nullptr || !windows.Show(view, on))
            return false;
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        canvas.flushSprites();
        windows.Draw(view.source, on, canvas.gui);
        canvas.flushGui();
        return true;
    };
    return Ui::TooltipPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheTooltips(GameFrame& frame)
{
    return OpenTheTooltips(frame, ShownTooltips);
}

Core::Expected<void, std::string> OpenTheTooltips(GameFrame& frame, std::span<const GameGui::TooltipDocument> documents)
{
    // The port captures the windows: it goes before them.
    CloseTheTooltips(frame);
    if (frame.context.gui == nullptr)
        return {};
    auto tooltips = GameGui::TooltipWindows::Open(*frame.context.gui, documents);
    if (!tooltips.HasValue())
        return Core::Unexpected("las ayudas no abren: " + tooltips.Error());
    frame.tooltips = std::move(tooltips).Value();
    frame.tooltipPorts = TooltipPortsOf(frame, *frame.tooltips);
    return {};
}

void CloseTheTooltips(GameFrame& frame)
{
    frame.tooltipPorts = {};
    frame.tooltips.reset();
}
} // namespace Client::Scenes
