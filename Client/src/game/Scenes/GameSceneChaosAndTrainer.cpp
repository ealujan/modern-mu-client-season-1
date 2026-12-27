#include "ChaosMix/ChaosBoxView.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Gui/ChaosBoxWindows.h"
#include "Gui/KeypadWindows.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"
#include "Warehouse/KeypadView.h"

#include <string>
#include <utility>

namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheChaosAndTheTrainer(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheChaosAndTheTrainer(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto chaos = GameGui::ChaosBoxWindows::Open(*frame.context.gui);
    if (!chaos.HasValue())
        return Core::Unexpected("la caja del caos no abre: " + chaos.Error());
    frame.chaosBox = std::move(chaos).Value();
    auto keypad = GameGui::KeypadWindows::Open(*frame.context.gui);
    if (!keypad.HasValue())
        return Core::Unexpected("el teclado del baúl no abre: " + keypad.Error());
    frame.keypad = std::move(keypad).Value();
    GameGui::ChaosBoxWindows& box = *frame.chaosBox;
    frame.context.world->States().chaosMix.ports.show = [&frame, &box](const ChaosMix::ChaosBoxView& view)
    { return ShowTheRightWindow(frame, box, view); };
    GameGui::KeypadWindows& keys = *frame.keypad;
    frame.context.world->States().keypadPorts.show = [&frame, &keys](const Warehouse::KeypadView& view)
    { return ShowTheWindowOn(frame, keys, view, Render::Canvas::Hud); };
    return {};
}

void CloseTheChaosAndTheTrainer(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        frame.context.world->States().chaosMix.ports = {};
        frame.context.world->States().keypadPorts = {};
    }
    frame.chaosBox.reset();
    frame.keypad.reset();
}
} // namespace Client::Scenes
