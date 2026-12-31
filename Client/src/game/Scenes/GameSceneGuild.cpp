#include "Core/Expected.h"
#include "Gui/GuildWindows.h"
#include "Guild/GuildView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>
#include <utility>

// The guild's documents (interface step 6, family 4b): opened at Enter, closed at Leave, with their ports for the HUD.
// Each layer is shown on its canvas at its point of the frame, and in a draw its document is drawn there, over what
// came before it and under what follows.
namespace Client::Scenes
{
namespace
{
// The canvas where a layer is laid out and drawn.
Render::CanvasTransform CanvasOf(const GameFrame& frame, Guild::GuildLayer layer)
{
    const bool onTheRight = layer == Guild::GuildLayer::Window || layer == Guild::GuildLayer::Create;
    return CanvasOf(frame, onTheRight ? Render::Canvas::Right : Render::Canvas::Hud);
}

Guild::GuildPorts GuildPortsOf(GameFrame& frame, GameGui::GuildWindows& windows)
{
    auto place = [&frame, &windows](Guild::GuildLayer layer, const Guild::GuildViews& views)
    { return windows.Place(layer, views, CanvasOf(frame, layer)); };
    auto show = [&frame, &windows](Guild::GuildLayer layer, const Guild::GuildViews& views)
    {
        const Render::CanvasTransform on = CanvasOf(frame, layer);
        windows.Show(layer, views, on);
        DrawTheDocument(frame, windows, on, layer);
    };
    return Guild::GuildPorts{.place = std::move(place), .show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheGuild(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheGuild(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.guild, frame, "el gremio no abre", frame.context.log); !opened.HasValue())
        return opened;
    frame.guildPorts = GuildPortsOf(frame, *frame.guild);
    frame.context.world->States().guild.ports = &frame.guildPorts;
    return {};
}

void CloseTheGuild(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().guild.ports = nullptr;
    frame.guildPorts = {};
    frame.guild.reset();
}
} // namespace Client::Scenes
