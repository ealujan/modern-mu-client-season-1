#include "Ui/OldWindowRuntime.h"

#include "Audio/SoundId.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLogWindow.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldRuntime.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>

namespace Client::Ui
{
bool GameTextInputBusy(const Kernel::WorldRuntime& runtime)
{
    const ChatFocus focus = runtime.chatInput.focus;
    const auto& panelDialog = runtime.panels.delegated.panelDialog;
    const bool panelField = PanelDialogHandle(panelDialog) != 0 && (panelDialog.flags & PanelDialogTextField) != 0;
    return runtime.ui.chatOpen || runtime.chatInput.dialogFieldOn || panelField || focus != ChatFocus::Game;
}

OldWindowGlobals OldWindowGlobalsOf(Kernel::WorldRuntime& runtime)
{
    GameUiState& ui = runtime.ui;
    Kernel::MouseState& mouse = runtime.mouse;
    return OldWindowGlobals{.leftHeld = mouse.leftHeld,
                            .leftClick = mouse.pendingClick,
                            .releasedClick = mouse.releasedClick,
                            .mouseOnUi = ui.mouseOnUi,
                            .hovered = ui.hovered,
                            .capture = ui.capture,
                            .pressedButton = ui.pressedButton,
                            .keyboardFocus = runtime.chatInput.focus,
                            .sound = runtime.lastSoundId,
                            .focusedList = ui.focusedList,
                            .wheel = ui.wheel,
                            .rightClick = ui.rightClick,
                            .doubleClick = ui.doubleClick,
                            .mouseUpdateTime = &mouse.updateTime,
                            .mouseUpdateTimeMax = &mouse.updateTimeMax,
                            .soundRequest = [&runtime](Audio::SoundId sound) { runtime.RequestSound(sound); }};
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
