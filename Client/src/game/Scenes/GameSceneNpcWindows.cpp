#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/NpcShopWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// The shop at its point of the frame: the view shown on the Right canvas and, in a draw, its document drawn there,
// after the batch with the ported 2D before it and before what follows. Its places come back to the fill.
Kernel::ShopLayout ShowTheNpcShop(const GameFrame& frame, GameGui::NpcShopWindows& windows, const Npc::ShopView& view)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    const Kernel::ShopLayout layout = windows.Show(view, right);
    if (frame.canvas != nullptr)
    {
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        canvas.flushSprites();
        windows.Draw(right, canvas.gui);
        canvas.flushGui();
    }
    return layout;
}
} // namespace

Core::Expected<void, std::string> OpenTheNpcWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheNpcWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::NpcShopWindows::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("la tienda no abre: " + opened.Error());
    frame.npcShop = std::move(opened).Value();
    GameGui::NpcShopWindows& shop = *frame.npcShop;
    frame.context.world->States().npcWindows.ports.showShop = [&frame, &shop](const Npc::ShopView& view)
    { return std::optional{ShowTheNpcShop(frame, shop, view)}; };
    return {};
}

void CloseTheNpcWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().npcWindows.ports = {};
    frame.npcShop.reset();
}
} // namespace Client::Scenes
