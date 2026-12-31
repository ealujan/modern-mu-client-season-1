#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Gui/CastleDocuments.h"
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

// The castle windows' documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for the
// HUD and their zones for the steps. A window is shown at its turn of stage 18 and in a draw it is drawn there, over
// what came before it and under what follows.
namespace Client::Scenes
{
namespace
{
using CastleSiege::CastleLayer;

CastleSiege::CastlePorts CastlePortsOf(GameFrame& frame, GameGui::CastleDocuments& documents)
{
    auto place = [&frame, &documents](CastleLayer layer, const CastleSiege::CastleViews& views)
    { documents.Place(layer, views, CanvasOf(frame, Render::Canvas::Right)); };
    auto zone = [&documents](CastleLayer layer, std::string_view name, int index)
    { return documents.Zone(layer, name, index); };
    auto show = [&frame, &documents](CastleLayer layer, const CastleSiege::CastleViews& views)
    {
        const Render::CanvasTransform canvas = CanvasOf(frame, Render::Canvas::Right);
        if (!documents.Show(layer, views, canvas))
            return false;
        DrawTheDocument(frame, documents, canvas, layer);
        return true;
    };
    return CastleSiege::CastlePorts{.place = std::move(place), .zone = std::move(zone), .show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheCastleWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the documents they capture go.
    CloseTheCastleWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.castleWindows, frame, "las ventanas del castillo no abren", frame.context.log);
        !opened.HasValue())
        return opened;
    frame.castlePorts = CastlePortsOf(frame, *frame.castleWindows);
    CastleSiege::CastleSiegeState& castle = frame.context.world->States().castleSiege;
    castle.windowPorts = &frame.castlePorts;
    SetTheZones<CastleLayer>(castle.windowZones, frame.castleWindows.get());
    return {};
}

void CloseTheCastleWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        CastleSiege::CastleSiegeState& castle = frame.context.world->States().castleSiege;
        castle.windowPorts = nullptr;
        SetTheZones<CastleLayer, GameGui::CastleDocuments>(castle.windowZones, nullptr);
    }
    frame.castlePorts = {};
    frame.castleWindows.reset();
}
} // namespace Client::Scenes
