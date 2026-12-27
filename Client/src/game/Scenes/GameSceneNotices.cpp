#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Events/EventNoticeView.h"
#include "Events/EventsState.h"
#include "Gui/EventNotices.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Ui/WindowZones.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The event notices' documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for the
// HUD and the event time and the outcome's zones for its step. A notice is shown and drawn at its point of the frame,
// after the batch with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
using Events::NoticeLayer;

Events::NoticePorts NoticePortsOf(GameFrame& frame, GameGui::EventNotices& documents)
{
    auto show = [&frame, &documents](NoticeLayer layer, const Events::NoticeViews& views)
    {
        const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
        const Render::CanvasTransform canvas = Render::ScreenLayout::For(screen).Transform(
            layer == NoticeLayer::Countdown ? Render::Canvas::Left : Render::Canvas::Hud);
        if (!documents.Show(layer, views, canvas) || frame.canvas == nullptr)
            return;
        documents.Draw(layer, canvas, frame.canvas->gui);
        if (layer == NoticeLayer::EventTime)
            frame.context.world->States().events.noticeZones.Drawn();
        if (!frame.canvas->gui.Commands().empty())
        {
            frame.canvas->flushSprites();
            frame.canvas->flushGui();
        }
    };
    return Events::NoticePorts{.show = std::move(show)};
}

// The outcome's button's zones, read from its document's first draw after each opening.
void SetTheZones(Events::EventsState& events, const GameGui::EventNotices* documents)
{
    Ui::WindowZones zones;
    if (documents != nullptr)
        zones = [documents](std::string_view zone, int index) { return documents->Zone(zone, index); };
    events.noticeZones.Set(std::move(zones));
}
} // namespace

Core::Expected<void, std::string> OpenTheEventNotices(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the documents they capture go.
    CloseTheEventNotices(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::EventNotices::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("los avisos de los eventos no abren: " + opened.Error());
    frame.noticeDocuments = std::move(opened).Value();
    frame.noticePorts = NoticePortsOf(frame, *frame.noticeDocuments);
    Events::EventsState& events = frame.context.world->States().events;
    events.noticePorts = &frame.noticePorts;
    SetTheZones(events, frame.noticeDocuments.get());
    return {};
}

void CloseTheEventNotices(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        Events::EventsState& events = frame.context.world->States().events;
        events.noticePorts = nullptr;
        SetTheZones(events, nullptr);
    }
    frame.noticePorts = {};
    frame.noticeDocuments.reset();
}
} // namespace Client::Scenes
