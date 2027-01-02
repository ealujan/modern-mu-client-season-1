#include "Core/Expected.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Gui/EventWindows.h"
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

// The event NPC windows' documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for
// the HUD and their zones for the steps. A window is shown at its turn of stage 18 and in a draw it is drawn there,
// over what came before it and under what follows.
namespace Client::Scenes
{
namespace
{
using Events::EventWindowLayer;

Events::EventWindowPorts EventPortsOf(GameFrame& frame, GameGui::EventWindows& windows)
{
    auto show = [&frame, &windows](EventWindowLayer layer, const Events::EventWindowViews& views)
    {
        const Render::CanvasTransform canvas = CanvasOf(frame, Render::Canvas::Right);
        windows.Show(layer, views, canvas);
        DrawTheDocument(frame, windows, canvas, layer);
    };
    return Events::EventWindowPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheEventWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheEventWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.eventWindows, frame, "las ventanas de los eventos no abren", frame.context.log);
        !opened.HasValue())
        return opened;
    frame.eventPorts = EventPortsOf(frame, *frame.eventWindows);
    Events::EventsState& events = frame.context.world->States().events;
    events.windowPorts = &frame.eventPorts;
    SetTheZones<EventWindowLayer>(events.windowZones, frame.eventWindows.get());
    return {};
}

void CloseTheEventWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        Events::EventsState& events = frame.context.world->States().events;
        events.windowPorts = nullptr;
        SetTheZones<EventWindowLayer, GameGui::EventWindows>(events.windowZones, nullptr);
    }
    frame.eventPorts = {};
    frame.eventWindows.reset();
}
} // namespace Client::Scenes
