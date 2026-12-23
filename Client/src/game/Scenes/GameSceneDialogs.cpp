#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/DialogWindows.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Ui/DialogView.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

// The dialogs' documents (interface step 6, family 7): opened at Enter, closed at Leave, with their ports for the HUD.
// At the dialogs' stage (0x637696) the open dialog's document is drawn after the batch with the ported 2D before it and
// before what follows.
namespace Client::Scenes
{
namespace
{
// The view shown, and in a draw its document drawn on the Hud canvas; nothing is flushed for a dialog with none.
void ShowTheDialog(const GameFrame& frame, GameGui::DialogWindows& windows, const Ui::DialogView& view)
{
    windows.ShowTheDialog(view);
    if (frame.canvas == nullptr || !view.open ||
        static_cast<std::size_t>(view.layer) >= GameGui::DialogDocumentNames.size())
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    windows.Draw(view.layer, Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Hud), canvas.gui);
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
    frame.context.world->States().dialogPorts.zones = &frame.dialogs->Zones();
    frame.context.world->States().dialogPorts.itemBox = [&windows = *frame.dialogs, world = frame.context.world]
    { return std::optional(windows.ItemBox(world->Dialogs())); };
    return {};
}

void CloseTheDialogs(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().dialogPorts = {};
    frame.dialogs.reset();
}
} // namespace Client::Scenes
