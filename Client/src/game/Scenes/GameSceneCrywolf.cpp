#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventsState.h"
#include "Gui/CrywolfWindows.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Ui/WindowZones.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// Crywolf's documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for the HUD and
// their zones for the steps. A piece is shown and drawn at its point of the frame, after the batch with the ported 2D
// before it and before what follows.
namespace Client::Scenes
{
namespace
{
using Events::Crywolf::CrywolfLayer;

Events::Crywolf::CrywolfPorts CrywolfPortsOf(GameFrame& frame, GameGui::CrywolfWindows& windows)
{
    auto show = [&frame, &windows](CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views)
    {
        const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
        const Render::CanvasTransform canvas = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
        if (!windows.Show(layer, views, canvas))
            return false;
        if (frame.canvas != nullptr)
        {
            frame.canvas->flushSprites();
            windows.Draw(layer, canvas, frame.canvas->gui);
            frame.canvas->flushGui();
        }
        return true;
    };
    return Events::Crywolf::CrywolfPorts{.show = std::move(show)};
}

// The zones of each piece's document, read from its first draw after it opens.
void SetTheZones(Events::EventsState& events, const GameGui::CrywolfWindows* windows)
{
    for (std::size_t layer = 0; layer < events.crywolfZones.size(); ++layer)
    {
        Ui::WindowZones zones;
        if (windows != nullptr)
        {
            zones = [windows, layer](std::string_view zone, int index)
            { return windows->Zone(static_cast<CrywolfLayer>(layer), zone, index); };
        }
        events.crywolfZones[layer].Set(std::move(zones));
    }
}
} // namespace

Core::Expected<void, std::string> OpenTheCrywolfWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the documents they capture go.
    CloseTheCrywolfWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::CrywolfWindows::Open(*frame.context.gui, frame.context.log);
    if (!opened.HasValue())
        return Core::Unexpected("las ventanas de Crywolf no abren: " + opened.Error());
    frame.crywolfWindows = std::move(opened).Value();
    frame.crywolfPorts = CrywolfPortsOf(frame, *frame.crywolfWindows);
    Events::EventsState& events = frame.context.world->States().events;
    events.crywolfPorts = &frame.crywolfPorts;
    SetTheZones(events, frame.crywolfWindows.get());
    return {};
}

void CloseTheCrywolfWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        Events::EventsState& events = frame.context.world->States().events;
        events.crywolfPorts = nullptr;
        SetTheZones(events, nullptr);
    }
    frame.crywolfPorts = {};
    frame.crywolfWindows.reset();
}
} // namespace Client::Scenes
