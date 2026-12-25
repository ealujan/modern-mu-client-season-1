#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"

#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Scenes
{
namespace
{
// An NPC's window at its point of the frame: the view shown on the Right canvas and, in a draw, its document drawn
// there, after the batch with the ported 2D before it and before what follows. Its places come back to the fill.
template <typename Windows, typename View>
auto ShowTheNpcWindow(const GameFrame& frame, Windows& windows, const View& view)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    const auto layout = windows.Show(view, right);
    if (frame.canvas != nullptr)
    {
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        canvas.flushSprites();
        windows.Draw(right, canvas.gui);
        canvas.flushGui();
    }
    return std::optional{layout};
}

// The window's documents on `host` into `windows`, and their port: the window shown when its fill hands its view.
template <typename Windows, typename View, typename Layout>
Core::Expected<void, std::string> OpenTheWindow(GameFrame& frame, std::unique_ptr<Windows>& windows,
                                                std::function<std::optional<Layout>(const View&)>& port,
                                                std::string_view what)
{
    auto opened = Windows::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected(std::format("{} no abre: {}", what, opened.Error()));
    windows = std::move(opened).Value();
    Windows& shown = *windows;
    port = [&frame, &shown](const View& view) { return ShowTheNpcWindow(frame, shown, view); };
    return {};
}
} // namespace

Core::Expected<void, std::string> OpenTheNpcWindows(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheNpcWindows(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    Npc::NpcWindowPorts& ports = frame.context.world->States().npcWindows.ports;
    if (auto shop = OpenTheWindow(frame, frame.npcShop, ports.showShop, "la tienda"); !shop.HasValue())
        return shop;
    if (auto vault = OpenTheWindow(frame, frame.vault, ports.showVault, "el baúl"); !vault.HasValue())
        return vault;
    return OpenTheWindow(frame, frame.agreement, ports.showAgreement, "la ventana 0x2000");
}

void CloseTheNpcWindows(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().npcWindows.ports = {};
    frame.npcShop.reset();
    frame.vault.reset();
    frame.agreement.reset();
}
} // namespace Client::Scenes
