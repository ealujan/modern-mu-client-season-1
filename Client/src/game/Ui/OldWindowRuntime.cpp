#include "Ui/OldWindowRuntime.h"

#include "Audio/SoundId.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLogWindow.h"
#include "Kernel/MouseState.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>

namespace Client::Ui
{
bool GameTextInputBusy(const Kernel::WorldState& world)
{
    const ChatFocus focus = world.ChatInput().focus;
    const auto& panelDialog = world.Panels().delegated.panelDialog;
    const bool panelField = PanelDialogHandle(panelDialog) != 0 && (panelDialog.flags & PanelDialogTextField) != 0;
    return world.GameUi().chatOpen || world.ChatInput().dialogFieldOn || panelField || focus != ChatFocus::Game;
}

OldWindowGlobals OldWindowGlobalsOf(Kernel::WorldState& world)
{
    GameUiState& ui = world.GameUi();
    Kernel::MouseState& mouse = world.Mouse();
    return OldWindowGlobals{.leftHeld = mouse.leftHeld,
                            .leftClick = mouse.pendingClick,
                            .releasedClick = mouse.releasedClick,
                            .mouseOnUi = ui.mouseOnUi,
                            .hovered = ui.hovered,
                            .capture = ui.capture,
                            .pressedButton = ui.pressedButton,
                            .keyboardFocus = world.ChatInput().focus,
                            .sound = world.LastSoundId(),
                            .focusedList = ui.focusedList,
                            .wheel = ui.wheel,
                            .rightClick = ui.rightClick,
                            .doubleClick = ui.doubleClick,
                            .mouseUpdateTime = &mouse.updateTime,
                            .mouseUpdateTimeMax = &mouse.updateTimeMax,
                            .soundRequest = [&world](Audio::SoundId sound) { world.RequestSound(sound); }};
}

bool PassesTheRegistryWindowGate(const OldWindowBase& base, GameUiState& ui, std::int32_t mouseX, std::int32_t mouseY)
{
    if (!MouseInRect(mouseX, mouseY, base.x, base.y, base.width, base.height, base.rectMode))
        return true;
    if (ui.hovered == 0)
    {
        if (ui.capture != 0 && ui.capture != base.id)
            return false;
        ui.hovered = base.id;
    }
    return base.state != ShownWindow || ui.hovered == base.id || ui.capture == base.id;
}
} // namespace Client::Ui
