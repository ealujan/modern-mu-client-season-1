#include "Core/Expected.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowViews.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameUiState.h"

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
    port = [&frame, &shown](const View& view) { return ShowTheRightWindow(frame, shown, view); };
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
    {
        frame.context.world->States().npcWindows.ports = {};
        // A skin's places go with its documents, as the trade's and the personal shop's do.
        Kernel::NpcWindowLayouts& layouts = frame.context.world->GameUi().npcLayouts;
        if (frame.npcShop != nullptr)
            layouts.shop = {};
        if (frame.vault != nullptr)
            layouts.vault = {};
        if (frame.agreement != nullptr)
            layouts.agreement = {};
    }
    frame.npcShop.reset();
    frame.vault.reset();
    frame.agreement.reset();
}
} // namespace Client::Scenes
