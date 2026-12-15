#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/CommandsWindows.h"
#include "Gui/DuelWindows.h"
#include "Gui/PartyWindows.h"
#include "Hud/CommandsView.h"
#include "Kernel/WorldState.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Social/DuelView.h"
#include "Social/SocialState.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The party's, the commands' and the duel's documents (interface step 6, family 4a): opened at Enter, closed at Leave,
// with their ports for the HUD. Each is shown on its canvas at its point of the frame, and in a draw its document is
// drawn there, after the batch with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
// The canvas where a window is laid out and drawn: the drawn screen's in a draw, the last drawn one's in a step
// (GameFrame::screen, the 640 x 480 reference before the first draw).
Render::CanvasTransform CanvasOf(const GameFrame& frame, Render::Canvas canvas)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    return Render::ScreenLayout::For(screen).Transform(canvas);
}

// A piece's document drawn, in a draw, after the ported batch before it.
template <typename Windows, typename... Layer>
void DrawTheDocument(const GameFrame& frame, Windows& windows, const Render::CanvasTransform& on, Layer... layer)
{
    if (frame.canvas == nullptr)
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    windows.Draw(layer..., on, canvas.gui);
    canvas.flushGui();
}

// The ports of the party's documents: the window's place, and each layer on the Right canvas.
Party::PartyPorts PartyPortsOf(GameFrame& frame, GameGui::PartyWindows& windows)
{
    auto place = [&frame, &windows](const Party::PartyView& view)
    { return windows.Place(view, CanvasOf(frame, Render::Canvas::Right)); };
    auto show = [&frame, &windows](Party::PartyLayer layer, const Party::PartyView& view)
    {
        const Render::CanvasTransform right = CanvasOf(frame, Render::Canvas::Right);
        windows.Show(layer, view, right);
        DrawTheDocument(frame, windows, right, layer);
    };
    return Party::PartyPorts{.place = std::move(place), .show = std::move(show)};
}

Hud::CommandsPorts CommandsPortsOf(GameFrame& frame, GameGui::CommandsWindows& windows)
{
    auto place = [&frame, &windows](const Hud::CommandsView& view)
    { return windows.Place(view, CanvasOf(frame, Render::Canvas::Right)); };
    auto show = [&frame, &windows](const Hud::CommandsView& view)
    {
        const Render::CanvasTransform right = CanvasOf(frame, Render::Canvas::Right);
        windows.Show(view, right);
        DrawTheDocument(frame, windows, right);
    };
    return Hud::CommandsPorts{.place = std::move(place), .show = std::move(show)};
}

// The duel's: the request's zones asked on the Hud canvas, where the step once compared the mouse with its rectangles
// (laid out first: the step runs before the draw), and each layer shown on it.
Social::DuelPorts DuelPortsOf(GameFrame& frame, GameGui::DuelWindows& windows)
{
    auto inZone = [&frame, &windows](std::string_view zone)
    {
        windows.Place(CanvasOf(frame, Render::Canvas::Hud));
        return windows.InZone(zone);
    };
    auto show = [&frame, &windows](Social::DuelLayer layer, const Social::DuelView& view)
    {
        const Render::CanvasTransform hud = CanvasOf(frame, Render::Canvas::Hud);
        windows.Show(layer, view, hud);
        DrawTheDocument(frame, windows, hud, layer);
    };
    return Social::DuelPorts{.inZone = std::move(inZone), .show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheParty(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheParty(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto party = GameGui::PartyWindows::Open(*frame.context.gui);
    if (!party.HasValue())
        return Core::Unexpected("la party no abre: " + party.Error());
    auto commands = GameGui::CommandsWindows::Open(*frame.context.gui);
    if (!commands.HasValue())
        return Core::Unexpected("los comandos no abren: " + commands.Error());
    auto duel = GameGui::DuelWindows::Open(*frame.context.gui);
    if (!duel.HasValue())
        return Core::Unexpected("el duelo no abre: " + duel.Error());
    frame.party = std::move(party).Value();
    frame.commands = std::move(commands).Value();
    frame.duel = std::move(duel).Value();
    frame.partyPorts = PartyPortsOf(frame, *frame.party);
    frame.duelPorts = DuelPortsOf(frame, *frame.duel);
    Session::RuntimeStates& states = frame.context.world->States();
    states.partyWindow.ports = &frame.partyPorts;
    states.commandsPorts = CommandsPortsOf(frame, *frame.commands);
    states.social.duelPorts = &frame.duelPorts;
    return {};
}

void CloseTheParty(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        Session::RuntimeStates& states = frame.context.world->States();
        states.partyWindow.ports = nullptr;
        states.commandsPorts = {};
        states.social.duelPorts = nullptr;
    }
    frame.partyPorts = {};
    frame.duelPorts = {};
    frame.party.reset();
    frame.commands.reset();
    frame.duel.reset();
}
} // namespace Client::Scenes
