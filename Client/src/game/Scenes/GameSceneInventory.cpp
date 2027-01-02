#include "Core/Expected.h"
#include "Gui/InventoryWindows.h"
#include "Hud/InventoryView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// A layer of the inventory at its point of the frame: the view shown on the Right canvas and, in a draw, its document
// drawn there, over what came before it and under what follows.
void ShowTheInventoryLayer(const GameFrame& frame, GameGui::InventoryWindows& windows, Hud::InventoryLayer layer,
                           const Hud::InventoryView& view)
{
    const Render::CanvasTransform right = CanvasOf(frame, Render::Canvas::Right);
    windows.Show(layer, view, right);
    DrawTheDocument(frame, windows, right, layer);
}
} // namespace

Core::Expected<void, std::string> OpenTheInventory(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the window they capture goes.
    CloseTheInventory(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.inventory, frame, "el inventario no abre"); !opened.HasValue())
        return opened;
    GameGui::InventoryWindows& windows = *frame.inventory;
    auto place = [&frame, &windows](const Hud::InventoryView& view)
    { return windows.Place(view, CanvasOf(frame, Render::Canvas::Right)); };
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
