#include "Core/Expected.h"
#include "Gui/QuestWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// The quest window's document (interface step 6): opened at Enter, closed at Leave, with its port for the HUD. It is
// shown at the quest's turn, before the 3D pass reads the column of the asked items, and in a draw it is drawn there,
// over what came before it and under what follows. With no window and no button it is not shown.
namespace Client::Scenes
{
namespace
{
Quests::QuestPorts QuestPortsOf(GameFrame& frame, GameGui::QuestWindows& windows)
{
    auto show = [&frame, &windows](const Quests::QuestView& view) -> std::optional<Kernel::QuestLayout>
    {
        if (view.window == 0 && !view.buttonShown)
            return std::nullopt;
        return ShowTheRightWindow(frame, windows, view);
    };
    return Quests::QuestPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheQuests(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheQuests(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    if (auto opened = OpenInto(frame.quests, frame, "la ventana de misiones no abre"); !opened.HasValue())
        return opened;
    frame.context.world->States().quest.ports = QuestPortsOf(frame, *frame.quests);
    return {};
}

void CloseTheQuests(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().quest.ports = {};
    frame.quests.reset();
}
} // namespace Client::Scenes
