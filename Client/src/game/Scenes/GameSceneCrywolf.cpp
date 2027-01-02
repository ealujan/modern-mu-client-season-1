#include "Core/Expected.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventsState.h"
#include "Gui/CrywolfWindows.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

// Crywolf's documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for the HUD and
// their zones for the steps. A piece is shown and drawn at its point of the frame, over what came before it and under
// what follows.
namespace Client::Scenes
{
namespace
{
using Events::Crywolf::CrywolfLayer;

Events::Crywolf::CrywolfPorts CrywolfPortsOf(GameFrame& frame, GameGui::CrywolfWindows& windows)
{
    auto show = [&frame, &windows](CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views)
    {
        const Render::CanvasTransform canvas = CanvasOf(frame, Render::Canvas::Hud);
        if (!windows.Show(layer, views, canvas))
            return false;
        DrawTheDocument(frame, windows, canvas, layer);
        return true;
    };
    return Events::Crywolf::CrywolfPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheCrywolfWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the documents they capture go.
    CloseTheCrywolfWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.crywolfWindows, frame, "las ventanas de Crywolf no abren", frame.context.log);
        !opened.HasValue())
        return opened;
    frame.crywolfPorts = CrywolfPortsOf(frame, *frame.crywolfWindows);
    Events::EventsState& events = frame.context.world->States().events;
    events.crywolfPorts = &frame.crywolfPorts;
    SetTheZones<CrywolfLayer>(events.crywolfZones, frame.crywolfWindows.get());
    return {};
}

void CloseTheCrywolfWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        Events::EventsState& events = frame.context.world->States().events;
        events.crywolfPorts = nullptr;
        SetTheZones<CrywolfLayer, GameGui::CrywolfWindows>(events.crywolfZones, nullptr);
    }
    frame.crywolfPorts = {};
    frame.crywolfWindows.reset();
}
} // namespace Client::Scenes
