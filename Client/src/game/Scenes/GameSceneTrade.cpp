#include "Core/Expected.h"
#include "Gui/TradeWindows.h"
#include "Hud/TradeView.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <string>
#include <utility>

namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheTrade(GameFrame& frame)
{
    // The port lives in the world, which outlives the frame: clear it before the window it captures goes.
    CloseTheTrade(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto opened = GameGui::TradeWindows::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("el comercio no abre: " + opened.Error());
    frame.trade = std::move(opened).Value();
    GameGui::TradeWindows& windows = *frame.trade;
    frame.context.world->States().tradePorts.show = [&frame, &windows](const Hud::TradeView& view)
    { return ShowTheRightWindow(frame, windows, view); };
    return {};
}

void CloseTheTrade(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        frame.context.world->States().tradePorts = {};
        // A skin's places go with its document.
        if (frame.trade != nullptr)
            frame.context.world->Hud().tradeLayout = {};
    }
    frame.trade.reset();
}
} // namespace Client::Scenes
