#include "Core/Expected.h"
#include "Gui/OldWindowDocuments.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"

#include <string>
#include <utility>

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
    auto windows = GameGui::OldWindowDocuments::Open(*frame.context.gui);
    if (!windows.HasValue())
        return Core::Unexpected("las ventanas viejas no abren: " + windows.Error());
    frame.oldWindows = std::move(windows).Value();
    return {};
}

void CloseTheOldWindows(GameFrame& frame)
{
    frame.oldWindows.reset();
}
} // namespace Client::Scenes
