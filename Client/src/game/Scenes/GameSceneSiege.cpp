#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/SiegeDocuments.h"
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

// The castle battle's documents (interface step 6, family 8): opened at Enter, closed at Leave, with their port for the
// HUD and their zones for the steps. A piece is shown and drawn at its point of the frame, after the batch with the
// ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
using CastleSiege::SiegeLayer;

Render::Canvas CanvasKindOf(SiegeLayer layer)
{
    if (layer == SiegeLayer::Weapon || layer == SiegeLayer::Gate || layer == SiegeLayer::Panel)
        return Render::Canvas::Right;
    return layer == SiegeLayer::SwitchHolders ? Render::Canvas::Left : Render::Canvas::Hud;
}

CastleSiege::SiegePorts SiegePortsOf(GameFrame& frame, GameGui::SiegeDocuments& documents)
{
    auto show = [&frame, &documents](SiegeLayer layer, const CastleSiege::SiegeViews& views)
    {
        const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
        const Render::CanvasTransform canvas = Render::ScreenLayout::For(screen).Transform(CanvasKindOf(layer));
        if (!documents.Show(layer, views, canvas))
            return false;
        if (frame.canvas != nullptr)
        {
            documents.Draw(layer, canvas, frame.canvas->gui);
            // The empty views reach the port in every HUD: a hidden document draws nothing and leaves the batch whole.
            if (!frame.canvas->gui.Commands().empty())
            {
                frame.canvas->flushSprites();
                frame.canvas->flushGui();
            }
        }
        return true;
    };
    return CastleSiege::SiegePorts{.show = std::move(show)};
}

// The zones of each piece's document, read from its first draw after it opens.
void SetTheZones(CastleSiege::CastleSiegeState& castle, const GameGui::SiegeDocuments* documents)
{
    for (std::size_t layer = 0; layer < castle.siegeZones.size(); ++layer)
    {
        Ui::WindowZones zones;
        if (documents != nullptr)
        {
            zones = [documents, layer](std::string_view zone, int index)
            { return documents->Zone(static_cast<SiegeLayer>(layer), zone, index); };
        }
        castle.siegeZones[layer].Set(std::move(zones));
    }
}
} // namespace

Core::Expected<void, std::string> OpenTheSiegeDocuments(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the documents they capture go.
    CloseTheSiegeDocuments(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::SiegeDocuments::Open(*frame.context.gui, frame.context.log);
    if (!opened.HasValue())
        return Core::Unexpected("las ventanas del asedio no abren: " + opened.Error());
    frame.siegeDocuments = std::move(opened).Value();
    frame.siegePorts = SiegePortsOf(frame, *frame.siegeDocuments);
    CastleSiege::CastleSiegeState& castle = frame.context.world->States().castleSiege;
    castle.siegePorts = &frame.siegePorts;
    SetTheZones(castle, frame.siegeDocuments.get());
    return {};
}

void CloseTheSiegeDocuments(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        CastleSiege::CastleSiegeState& castle = frame.context.world->States().castleSiege;
        castle.siegePorts = nullptr;
        SetTheZones(castle, nullptr);
    }
    frame.siegePorts = {};
    frame.siegeDocuments.reset();
}
} // namespace Client::Scenes
