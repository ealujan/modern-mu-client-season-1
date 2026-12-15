#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/InventoryWindows.h"
#include "Hud/InventoryView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// The Right canvas where the inventory is laid out and drawn: the drawn screen's in a draw, the last drawn one's in a
// step (GameFrame::screen, the 640 x 480 reference before the first draw).
Render::CanvasTransform RightCanvasOf(const GameFrame& frame)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
}

// A layer of the inventory at its point of the frame: the view shown on the Right canvas and, in a draw, its document
// drawn there, after the batch with the ported 2D before it and before what follows.
void ShowTheInventoryLayer(const GameFrame& frame, GameGui::InventoryWindows& windows, Hud::InventoryLayer layer,
                           const Hud::InventoryView& view)
{
    const Render::CanvasTransform right = RightCanvasOf(frame);
    windows.Show(layer, view, right);
    if (frame.canvas == nullptr)
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    windows.Draw(layer, right, canvas.gui);
    canvas.flushGui();
}
} // namespace

Core::Expected<void, std::string> OpenTheInventory(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the window they capture goes.
    if (frame.context.world != nullptr)
        frame.context.world->States().inventoryPorts = {};
    frame.inventory.reset();
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::InventoryWindows::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("el inventario no abre: " + opened.Error());
    frame.inventory = std::move(opened).Value();
    GameGui::InventoryWindows& windows = *frame.inventory;
    auto place = [&frame, &windows](const Hud::InventoryView& view)
    { return windows.Place(view, RightCanvasOf(frame)); };
    auto show = [&frame, &windows](Hud::InventoryLayer layer, const Hud::InventoryView& view)
    { ShowTheInventoryLayer(frame, windows, layer, view); };
    frame.context.world->States().inventoryPorts =
        Hud::InventoryPorts{.place = std::move(place), .show = std::move(show)};
    return {};
}

void CloseTheInventory(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().inventoryPorts = {};
    frame.inventory.reset();
}
} // namespace Client::Scenes
