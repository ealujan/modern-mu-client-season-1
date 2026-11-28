#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Ui/GameKeys.h"
#include "Ui/GameUiState.h"

#include <gtest/gtest.h>

#include <cstdint>

// Client::Ui::KeyEdge, 0x553520(vk): true once per press, on the latch of the key's virtual key. And
// Client::Ui::OldWindowKeyEdge, the same for the six keys the old windows read (Esc, F5, F6, Enter, F and Tab).
namespace
{
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Ui::GameUiState;

void Press(InputState& input, Key key)
{
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = key});
}

void Release(InputState& input, Key key)
{
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyUp, .key = key});
}

TEST(GameKeysTest, LettersAndDigitsCarryTheirVirtualKey)
{
    EXPECT_EQ(Client::Ui::Letter('F').key, Key::F);
    EXPECT_EQ(Client::Ui::Letter('F').virtualKey, 'F');
    EXPECT_EQ(Client::Ui::Digit(7).key, Key::Digit7);
    EXPECT_EQ(Client::Ui::Digit(7).virtualKey, '7');
}

TEST(GameKeysTest, AHeldKeyAnswersOnceUntilReleased)
{
    GameUiState ui;
    InputState input;
    Press(input, Key::Escape);

    EXPECT_TRUE(Client::Ui::KeyEdge(ui, input, Client::Ui::EscapeKey));
    EXPECT_FALSE(Client::Ui::KeyEdge(ui, input, Client::Ui::EscapeKey));
    Release(input, Key::Escape);
    EXPECT_FALSE(Client::Ui::KeyEdge(ui, input, Client::Ui::EscapeKey));
    Press(input, Key::Escape);
    EXPECT_TRUE(Client::Ui::KeyEdge(ui, input, Client::Ui::EscapeKey));
}

TEST(GameKeysTest, TheOldWindowsReadOnlyTheirSixKeys)
{
    GameUiState ui;
    InputState input;
    Press(input, Key::Tab);
    Press(input, Key::PageUp);

    EXPECT_TRUE(Client::Ui::OldWindowKeyEdge(ui, input, Client::Ui::TabKey.virtualKey));
    EXPECT_FALSE(Client::Ui::OldWindowKeyEdge(ui, input, Client::Ui::PageUpKey.virtualKey));
    EXPECT_EQ(ui.keyLatches[Client::Ui::PageUpKey.virtualKey], 0);
}

// The old windows and the rest of the UI share the latch: a key the UI took is not new for them.
TEST(GameKeysTest, TheOldWindowsShareTheLatchWithTheUi)
{
    GameUiState ui;
    InputState input;
    Press(input, Key::Enter);

    ASSERT_TRUE(Client::Ui::KeyEdge(ui, input, Client::Ui::EnterKey));
    EXPECT_FALSE(Client::Ui::OldWindowKeyEdge(ui, input, std::uint8_t{0x0d}));
}
} // namespace
