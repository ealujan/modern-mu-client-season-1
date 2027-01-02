#include "Core/Expected.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"

#include <string>

// The old windows' documents (interface step 6, family 4c): opened at Enter and closed at Leave. The stage "old
// windows" shows each window at its turn in the manager's order (GameInterfacePass.cpp), and the window list after
// them.
namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheOldWindows(GameFrame& frame)
{
    CloseTheOldWindows(frame);
    if (frame.context.gui == nullptr)
        return {};
    if (auto opened = OpenInto(frame.oldWindows, frame, "las ventanas viejas no abren"); !opened.HasValue())
        return opened;
    return {};
}

void CloseTheOldWindows(GameFrame& frame)
{
    frame.oldWindows.reset();
}
} // namespace Client::Scenes
