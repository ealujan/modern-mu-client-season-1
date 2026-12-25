#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Gui/EventWindows.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Ui/WindowZones.h"

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The event NPC windows' documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for
// the HUD and their zones for the steps. A window is shown at its turn of stage 18 and in a draw it is drawn there,
// after the batch with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
using Events::EventWindowLayer;

Events::EventWindowPorts EventPortsOf(GameFrame& frame, GameGui::EventWindows& windows)
{
    auto show = [&frame, &windows](EventWindowLayer layer, const Events::EventWindowViews& views)
    {
        // The chips' window has no document: the game draws it.
        if (layer == EventWindowLayer::Chips)
            return false;
        const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
        const Render::CanvasTransform canvas = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        windows.Show(layer, views, canvas);
        if (frame.canvas != nullptr)
        {
            frame.canvas->flushSprites();
            windows.Draw(layer, canvas, frame.canvas->gui);
            frame.canvas->flushGui();
        }
        return true;
    };
    return Events::EventWindowPorts{.show = std::move(show)};
}

// The zones of each window's document, for the game to read from its first draw after it opens.
void SetTheZones(Events::EventsState& events, const GameGui::EventWindows* windows)
{
    for (std::size_t layer = 0; layer < events.windowZones.size(); ++layer)
    {
        Ui::WindowZones zones;
        if (windows != nullptr)
        {
            zones = [windows, layer](std::string_view zone, int index)
            { return windows->Zone(static_cast<EventWindowLayer>(layer), zone, index); };
        }
        events.windowZones[layer].Set(std::move(zones));
    }
}
} // namespace

Core::Expected<void, std::string> OpenTheEventWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheEventWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::EventWindows::Open(*frame.context.gui, frame.context.log);
    if (!opened.HasValue())
        return Core::Unexpected("las ventanas de los eventos no abren: " + opened.Error());
    frame.eventWindows = std::move(opened).Value();
    frame.eventPorts = EventPortsOf(frame, *frame.eventWindows);
    Events::EventsState& events = frame.context.world->States().events;
    events.windowPorts = &frame.eventPorts;
    SetTheZones(events, frame.eventWindows.get());
    return {};
}

void CloseTheEventWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        Events::EventsState& events = frame.context.world->States().events;
        events.windowPorts = nullptr;
        SetTheZones(events, nullptr);
    }
    frame.eventPorts = {};
    frame.eventWindows.reset();
}
} // namespace Client::Scenes
