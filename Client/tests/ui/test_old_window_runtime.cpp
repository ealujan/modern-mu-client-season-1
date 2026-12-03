#include "Audio/SoundId.h"
#include "Ui/ChatInput.h"
#include "Kernel/MouseState.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindowRuntime.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>

// Client::Ui::GameTextInputBusy (0x6578e0) and Client::Ui::OldWindowGlobalsOf: what the old windows read from the
// game's runtime.
namespace
{
using Client::Ui::ChatFocus;

class OldWindowRuntimeTest : public ::testing::Test
{
protected:
    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Kernel::WorldState& World()
    {
        return *m_world;
    }

private:
    std::unique_ptr<Client::Kernel::WorldState> m_world = std::make_unique<Client::Kernel::WorldState>();
};

TEST_F(OldWindowRuntimeTest, NoTextFieldIsBusyAtFirst)
{
    EXPECT_FALSE(Client::Ui::GameTextInputBusy(World()));
}

TEST_F(OldWindowRuntimeTest, TheOpenChatIsBusy)
{
    World().GameUi().chatOpen = true;

    EXPECT_TRUE(Client::Ui::GameTextInputBusy(World()));
}

TEST_F(OldWindowRuntimeTest, AFocusOtherThanTheGameIsBusy)
{
    World().ChatInput().focus = ChatFocus::OldWindow;

    EXPECT_TRUE(Client::Ui::GameTextInputBusy(World()));
}

TEST_F(OldWindowRuntimeTest, TheDialogsFieldIsBusy)
{
    World().ChatInput().dialogFieldOn = true;

    EXPECT_TRUE(Client::Ui::GameTextInputBusy(World()));
}

// The panels' dialog is busy only open and with its text field.
TEST_F(OldWindowRuntimeTest, ThePanelDialogIsBusyOnlyOpenWithItsTextField)
{
    Client::Ui::PanelDialogState& dialog = World().Panels().delegated.panelDialog;
    dialog.flags = Client::Ui::PanelDialogTextField;
    EXPECT_FALSE(Client::Ui::GameTextInputBusy(World()));

    dialog.opened = 1;
    EXPECT_TRUE(Client::Ui::GameTextInputBusy(World()));

    dialog.flags = 0;
    EXPECT_FALSE(Client::Ui::GameTextInputBusy(World()));
}

TEST_F(OldWindowRuntimeTest, TheGlobalsAreTheRuntimes)
{
    Client::Session::RuntimeStates& runtime = States();
    const Client::Ui::OldWindowGlobals globals = Client::Ui::OldWindowGlobalsOf(World());

    EXPECT_EQ(&globals.leftHeld, &runtime.mouse.leftHeld);
    EXPECT_EQ(&globals.leftClick, &runtime.mouse.pendingClick);
    EXPECT_EQ(&globals.releasedClick, &runtime.mouse.releasedClick);
    EXPECT_EQ(&globals.mouseOnUi, &runtime.ui.mouseOnUi);
    EXPECT_EQ(&globals.hovered, &runtime.ui.hovered);
    EXPECT_EQ(&globals.capture, &runtime.ui.capture);
    EXPECT_EQ(&globals.pressedButton, &runtime.ui.pressedButton);
    EXPECT_EQ(&globals.keyboardFocus, &runtime.chatInput.focus);
    EXPECT_EQ(&globals.sound, &runtime.lastSoundId);
    EXPECT_EQ(&globals.focusedList, &runtime.ui.focusedList);
    EXPECT_EQ(&globals.wheel, &runtime.ui.wheel);
    EXPECT_EQ(&globals.rightClick, &runtime.ui.rightClick);
    EXPECT_EQ(&globals.doubleClick, &runtime.ui.doubleClick);
    EXPECT_EQ(globals.mouseUpdateTime, &runtime.mouse.updateTime);
    EXPECT_EQ(globals.mouseUpdateTimeMax, &runtime.mouse.updateTimeMax);
}

// A sound the windows ask for is the game's request, which keeps it as the last one.
TEST_F(OldWindowRuntimeTest, AWindowsSoundGoesToTheGame)
{
    Client::Session::RuntimeStates& runtime = States();
    const Client::Ui::OldWindowGlobals globals = Client::Ui::OldWindowGlobalsOf(World());
    constexpr Client::Audio::SoundId Click{0x19};

    globals.soundRequest(Click);

    EXPECT_EQ(runtime.lastSoundId, std::optional<Client::Audio::SoundId>(Click));
}
} // namespace
