#include "ChaosMix/ChaosBoxView.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Gui/ChaosBoxWindows.h"
#include "Gui/KeypadWindows.h"
#include "Gui/TrainerWindows.h"
#include "Kernel/WorldState.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"
#include "Warehouse/KeypadView.h"

#include <string>

namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheChaosAndTheTrainer(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheChaosAndTheTrainer(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.chaosBox, frame, "la caja del caos no abre"); !opened.HasValue())
        return opened;
    if (auto opened = OpenInto(frame.keypad, frame, "el teclado del baúl no abre"); !opened.HasValue())
        return opened;
    if (auto opened = OpenInto(frame.trainer, frame, "el entrenador no abre"); !opened.HasValue())
        return opened;
    GameGui::ChaosBoxWindows& box = *frame.chaosBox;
    frame.context.world->States().chaosMix.ports.show = [&frame, &box](const ChaosMix::ChaosBoxView& view)
    { return ShowTheRightWindow(frame, box, view); };
    GameGui::KeypadWindows& keys = *frame.keypad;
    frame.context.world->States().keypadPorts.show = [&frame, &keys](const Warehouse::KeypadView& view)
    { return ShowTheWindowOn(frame, keys, view, Render::Canvas::Hud); };
    GameGui::TrainerWindows& pets = *frame.trainer;
    PetTrainer::TrainerPorts& trainerPorts = frame.context.world->States().npcWindows.trainerPorts;
    trainerPorts.showSmall = [&frame, &pets](const PetTrainer::TrainerSmallView& view)
    { return ShowTheRightWindow(frame, pets, view); };
    trainerPorts.showBox = [&frame, &pets](const PetTrainer::TrainerBoxView& view)
    { return ShowTheRightWindow(frame, pets, view); };
    return {};
}

void CloseTheChaosAndTheTrainer(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        frame.context.world->States().chaosMix.ports = {};
        frame.context.world->States().keypadPorts = {};
        frame.context.world->States().npcWindows.trainerPorts = {};
    }
    frame.chaosBox.reset();
    frame.keypad.reset();
    frame.trainer.reset();
}
} // namespace Client::Scenes
