#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/DialogWindows.h"
#include "Guild/GuildState.h"
#include "Hud/MoveWindowView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Ui/DialogView.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// The dialogs' documents (interface step 6, family 7), with the panels' dialog's and the /move window's: opened at
// Enter, closed at Leave, with their ports for the HUD. At the dialogs' stage (0x637696) the open dialog's document is
// drawn after the batch with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
// The view shown, and in a draw its document drawn on the Hud canvas; nothing is flushed for a dialog with none.
void ShowTheDialog(const GameFrame& frame, GameGui::DialogWindows& windows, const Ui::DialogView& view)
{
    windows.ShowTheDialog(view);
    if (frame.canvas == nullptr || !view.open || !Ui::HasADocument(view.layer))
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    windows.Draw(view.layer, Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Hud), canvas.gui);
    canvas.flushGui();
}

// The same for the /move window, on the Left canvas, whose mouse its step reads.
void ShowTheMoveWindow(const GameFrame& frame, GameGui::DialogWindows& windows, const Hud::MoveWindowView& view)
{
    windows.ShowTheMoveWindow(view);
    if (frame.canvas == nullptr || !view.open)
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    windows.DrawTheMoveWindow(Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Left), canvas.gui);
    canvas.flushGui();
}
} // namespace

Core::Expected<void, std::string> OpenTheDialogs(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheDialogs(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto dialogs = GameGui::DialogWindows::Open(*frame.context.gui);
    if (!dialogs.HasValue())
        return Core::Unexpected("los diálogos no abren: " + dialogs.Error());
    frame.dialogs = std::move(dialogs).Value();
    frame.context.world->States().dialogPorts.show = [&frame, &windows = *frame.dialogs](const Ui::DialogView& view)
    { ShowTheDialog(frame, windows, view); };
    frame.context.world->States().guild.dialogPorts.show = frame.context.world->States().dialogPorts.show;
    frame.context.world->States().guild.dialogPorts.zones = &frame.dialogs->PanelZones();
    frame.context.world->States().movePorts.show = [&frame, &windows = *frame.dialogs](const Hud::MoveWindowView& view)
    { ShowTheMoveWindow(frame, windows, view); };
    frame.context.world->States().movePorts.zones = &frame.dialogs->MoveZones();
    frame.context.world->States().dialogPorts.zones = &frame.dialogs->Zones();
    frame.context.world->States().dialogPorts.itemBox = [&windows = *frame.dialogs, world = frame.context.world]
    { return std::optional(windows.ItemBox(world->Dialogs())); };
    return {};
}

void CloseTheDialogs(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        frame.context.world->States().dialogPorts = {};
        frame.context.world->States().guild.dialogPorts = {};
        frame.context.world->States().movePorts = {};
    }
    frame.dialogs.reset();
}
} // namespace Client::Scenes
