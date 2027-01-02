#include "Core/Expected.h"
#include "Hud/CharacterView.h"
#include "Kernel/WorldState.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>

// The character window's document (interface step 6): opened at Enter, closed at Leave, with its port for the HUD. It
// is shown on the Right canvas at the window's turn, and in a draw it is drawn there, over what came before it and
// under what follows.
namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheCharacter(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the window they capture goes.
    CloseTheCharacter(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.character, frame, "la ventana del personaje no abre"); !opened.HasValue())
        return opened;
    frame.context.world->States().characterPorts.show =
        [&frame, &windows = *frame.character](const Hud::CharacterView& view)
    { return ShowTheRightWindow(frame, windows, view); };
    return {};
}

void CloseTheCharacter(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().characterPorts = {};
    frame.character.reset();
}
} // namespace Client::Scenes
