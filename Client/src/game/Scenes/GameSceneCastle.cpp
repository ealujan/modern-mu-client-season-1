#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/CastleDocuments.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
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

// The castle windows' documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for the
// HUD and their zones for the steps. A window is shown at its turn of stage 18 and in a draw it is drawn there, after
// the batch with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
using CastleSiege::CastleLayer;

Render::CanvasTransform CanvasOf(const GameFrame& frame)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
}

CastleSiege::CastlePorts CastlePortsOf(GameFrame& frame, GameGui::CastleDocuments& documents)
{
    auto place = [&frame, &documents](CastleLayer layer, const CastleSiege::CastleViews& views)
    { documents.Place(layer, views, CanvasOf(frame)); };
    auto zone = [&documents](CastleLayer layer, std::string_view name, int index)
    { return documents.Zone(layer, name, index); };
    auto show = [&frame, &documents](CastleLayer layer, const CastleSiege::CastleViews& views)
    {
        const Render::CanvasTransform canvas = CanvasOf(frame);
        if (!documents.Show(layer, views, canvas))
            return false;
        if (frame.canvas != nullptr)
        {
            frame.canvas->flushSprites();
            documents.Draw(layer, canvas, frame.canvas->gui);
            frame.canvas->flushGui();
        }
        return true;
    };
    return CastleSiege::CastlePorts{.place = std::move(place), .zone = std::move(zone), .show = std::move(show)};
}

// The zones of each window's document, for the steps to read from its first draw after it opens.
void SetTheZones(CastleSiege::CastleSiegeState& castle, const GameGui::CastleDocuments* documents)
{
    for (std::size_t layer = 0; layer < castle.windowZones.size(); ++layer)
    {
        Ui::WindowZones zones;
        if (documents != nullptr)
        {
            zones = [documents, layer](std::string_view zone, int index)
            { return documents->Zone(static_cast<CastleLayer>(layer), zone, index); };
        }
        castle.windowZones[layer].Set(std::move(zones));
    }
}
} // namespace

Core::Expected<void, std::string> OpenTheCastleWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the documents they capture go.
    CloseTheCastleWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::CastleDocuments::Open(*frame.context.gui, frame.context.log);
    if (!opened.HasValue())
        return Core::Unexpected("las ventanas del castillo no abren: " + opened.Error());
    frame.castleWindows = std::move(opened).Value();
    frame.castlePorts = CastlePortsOf(frame, *frame.castleWindows);
    CastleSiege::CastleSiegeState& castle = frame.context.world->States().castleSiege;
    castle.windowPorts = &frame.castlePorts;
    SetTheZones(castle, frame.castleWindows.get());
    return {};
}

void CloseTheCastleWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        CastleSiege::CastleSiegeState& castle = frame.context.world->States().castleSiege;
        castle.windowPorts = nullptr;
        SetTheZones(castle, nullptr);
    }
    frame.castlePorts = {};
    frame.castleWindows.reset();
}
} // namespace Client::Scenes
