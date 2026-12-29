#include "Ui/PanelDialog.h"

#include "Core/Expected.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/ChatInput.h"
#include "Ui/OldWindows.h"
#include "Ui/Widget.h"
#include "Audio/SoundId.h"

#include "support/LetterMeasure.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The panels' dialog (CL9 milestone 8; 06 § El diálogo de los paneles): 0x6600d0, 0x660350, 0x6603c0, 0x660410,
// 0x660580, 0x6605b0 and the part of 0x660830 that places the buttons. The lines are invented.
namespace
{
using Client::Render::Text::FontKind;
using Client::Render::Text::ITextMeasure;
using Client::Render::Text::TextExtent;
using Client::Ui::OldWindowGlobals;
using Client::Ui::PanelDialogOpening;
using Client::Ui::PanelDialogOwner;
using Client::Ui::PanelDialogRequest;
using Client::Ui::PanelDialogState;

using Client::Tests::LetterMeasure;

constexpr std::uint32_t OpenedAt = 0x1234;

class PanelDialogTest : public ::testing::Test
{
protected:
    PanelDialogOpening Open(std::uint32_t flags, std::vector<std::string> lines = {"Un pedido", "", "Acepta?"},
                            PanelDialogOwner owner = PanelDialogOwner::GuildJoin, std::uint32_t now = OpenedAt)
    {
        m_lines = std::move(lines);
        return Client::Ui::OpenThePanelDialog(
            m_dialog, PanelDialogRequest{.lines = m_lines, .flags = flags, .owner = owner, .placed = 0}, m_letters,
            FontKind::Normal, now);
    }

    Client::Ui::PanelDialogAnswer Recorder(bool closes = true)
    {
        return [this, closes](PanelDialogOwner owner, std::uint32_t reason) -> Client::Core::Expected<bool, std::string>
        {
            m_answers.emplace_back(owner, reason);
            return closes;
        };
    }

    OldWindowGlobals Globals()
    {
        return OldWindowGlobals{.leftHeld = m_leftHeld,
                                .leftClick = m_leftClick,
                                .releasedClick = m_released,
                                .mouseOnUi = m_mouseOnUi,
                                .hovered = m_hovered,
                                .capture = m_capture,
                                .pressedButton = m_pressedButton,
                                .keyboardFocus = m_focus,
                                .sound = m_sound,
                                .focusedList = m_focusedList,
                                .wheel = m_wheel,
                                .rightClick = m_rightClick,
                                .doubleClick = m_doubleClick};
    }

    PanelDialogState m_dialog;
    LetterMeasure m_letters;
    std::vector<std::string> m_lines;
    std::vector<std::pair<PanelDialogOwner, std::uint32_t>> m_answers;
    bool m_leftHeld = false;
    bool m_leftClick = false;
    bool m_released = false;
    std::uint8_t m_mouseOnUi = 0;
    std::int32_t m_hovered = 0;
    std::int32_t m_capture = 0;
    std::int32_t m_pressedButton = 0;
    Client::Ui::ChatFocus m_focus{};
    std::optional<Client::Audio::SoundId> m_sound;
    std::int32_t m_focusedList = 0;
    std::int32_t m_wheel = 0;
    bool m_rightClick = false;
    bool m_doubleClick = false;
};

// 0x6600d0: the height adds cy + 2 per non-empty line, 0x3f with buttons (0x2b without them) and 0x11 for the field
// and for the timer; the width is 0xd5 and the timer ends 5000 ms later.
TEST_F(PanelDialogTest, OpeningMeasuresTheLinesAndStartsTheTimer)
{
    ASSERT_EQ(Open(Client::Ui::PanelDialogConfirm), PanelDialogOpening::Opened);
    EXPECT_EQ(m_dialog.opened, OpenedAt);
    EXPECT_EQ(Client::Ui::PanelDialogHandle(m_dialog), OpenedAt);
    EXPECT_EQ(m_dialog.lineCount, 3);
    EXPECT_EQ(m_dialog.lines[0], "Un pedido");
    EXPECT_EQ(m_dialog.width, 0xd5);
    EXPECT_EQ(m_dialog.height, 2 * (13 + 2) + 0x3f);
    EXPECT_EQ(m_dialog.timerEnd, OpenedAt + 5000);
    EXPECT_EQ(m_dialog.owner, PanelDialogOwner::GuildJoin);

    m_dialog = PanelDialogState{};
    ASSERT_EQ(Open(Client::Ui::PanelDialogTimed | Client::Ui::PanelDialogTextField), PanelDialogOpening::Opened);
    EXPECT_EQ(m_dialog.height, 2 * (13 + 2) + 0x2b + 0x11 + 0x11);
}

// 0x6600d6 and 0x6600f9: with more than ten lines or another one open, it does not open.
TEST_F(PanelDialogTest, ItDoesNotOpenWithTooManyLinesOrWhenBusy)
{
    EXPECT_EQ(Open(Client::Ui::PanelDialogOk, std::vector<std::string>(11, "x")), PanelDialogOpening::TooManyLines);
    EXPECT_EQ(m_dialog.opened, 0u);
    ASSERT_EQ(Open(Client::Ui::PanelDialogOk), PanelDialogOpening::Opened);
    EXPECT_EQ(Open(Client::Ui::PanelDialogOk, {"otro"}, PanelDialogOwner::Relationship, 99), PanelDialogOpening::Busy);
    EXPECT_EQ(m_dialog.opened, OpenedAt);
    EXPECT_EQ(m_dialog.owner, PanelDialogOwner::GuildJoin);
}

// 0x660163..0x66017b: strcpy up to the '\0' into a 0x100-byte slot. 0xff fit whole (what follows the '\0' is not
// copied); with 0x100 or more the original runs into the next slot (Q-C1305): MuRet neither opens it nor touches it.
TEST_F(PanelDialogTest, ALineOfTheWholeSlotOrMoreIsNotOpened)
{
    const std::string fits(0xff, 'a');
    ASSERT_EQ(Open(Client::Ui::PanelDialogOk, {fits + std::string(1, '\0') + "resto", "b"}),
              PanelDialogOpening::Opened);
    EXPECT_EQ(m_dialog.lines[0], fits);
    EXPECT_EQ(m_dialog.lines[1], "b");

    m_dialog.opened = 0;
    EXPECT_EQ(
        Open(Client::Ui::PanelDialogConfirm, {"otro", std::string(0x100, 'c')}, PanelDialogOwner::Relationship, 99),
        PanelDialogOpening::LineTooLong);
    EXPECT_EQ(m_dialog.opened, 0u);
    EXPECT_EQ(m_dialog.owner, PanelDialogOwner::GuildJoin);
    EXPECT_EQ(m_dialog.lines[0], fits);
    EXPECT_EQ(m_dialog.flags, Client::Ui::PanelDialogOk);
}

// 0xff letters, in 0x1fe bytes.
TEST_F(PanelDialogTest, TheSlotsRoomIsOfLetters)
{
    std::string accents;
    for (int letter = 0; letter < 0xff; ++letter)
        accents += "é";

    EXPECT_EQ(Open(Client::Ui::PanelDialogOk, {accents}), PanelDialogOpening::Opened);
    EXPECT_EQ(m_dialog.lines[0], accents);
}

// 0x6d69a8: the busy dialog notice, the bytes of main.exe up to its '\0'.
TEST(PanelDialogBusyNoticeTest, IsTheEucKrTextOfTheBinary)
{
    constexpr std::array<std::uint8_t, 25> Binary{0xc0, 0xcc, 0xb9, 0xcc, 0x20, 0xc6, 0xcb, 0xbe, 0xf7,
                                                  0xc3, 0xa2, 0xc0, 0xcc, 0x20, 0xb6, 0xb0, 0x20, 0xc0,
                                                  0xd6, 0xbd, 0xc0, 0xb4, 0xcf, 0xb4, 0xd9};
    std::string expected;
    for (const std::uint8_t byte : Binary)
        expected.push_back(static_cast<char>(byte));
    expected.push_back('.');
    EXPECT_EQ(Client::Ui::PanelDialogBusyNotice, expected);
    EXPECT_EQ(Client::Ui::PanelDialogBusyNoticeType, 1);
}

// 0x660410: Esc answers by the buttons (0x50 with Confirm) and closes; Enter without the field is not its own; when
// the function returns 0, it stays open.
TEST_F(PanelDialogTest, TheKeysAnswerByTheButtons)
{
    ASSERT_EQ(Open(Client::Ui::PanelDialogConfirm), PanelDialogOpening::Opened);
    auto enter = Client::Ui::ThePanelDialogKey(m_dialog, 0x0d, Recorder());
    ASSERT_TRUE(enter.HasValue());
    EXPECT_FALSE(enter.Value());
    EXPECT_TRUE(m_answers.empty());

    auto kept = Client::Ui::ThePanelDialogKey(m_dialog, 0x1b, Recorder(false));
    ASSERT_TRUE(kept.HasValue());
    EXPECT_TRUE(kept.Value());
    EXPECT_NE(m_dialog.opened, 0u);

    auto escape = Client::Ui::ThePanelDialogKey(m_dialog, 0x1b, Recorder());
    ASSERT_TRUE(escape.HasValue());
    EXPECT_TRUE(escape.Value());
    EXPECT_EQ(m_dialog.opened, 0u);
    EXPECT_EQ(m_dialog.owner, PanelDialogOwner::None);
    const std::vector<std::pair<PanelDialogOwner, std::uint32_t>> expected{{PanelDialogOwner::GuildJoin, 0x50},
                                                                           {PanelDialogOwner::GuildJoin, 0x50}};
    EXPECT_EQ(m_answers, expected);

    // Closed, 0x660410 returns 0.
    auto closed = Client::Ui::ThePanelDialogKey(m_dialog, 0x1b, Recorder());
    ASSERT_TRUE(closed.HasValue());
    EXPECT_FALSE(closed.Value());
}

// 0x6603c0: each button's cancel reason, regardless of what the function returns.
TEST_F(PanelDialogTest, CancellingAnswersWithTheCancelReason)
{
    const std::array<std::pair<std::uint32_t, std::uint32_t>, 4> cases{{{Client::Ui::PanelDialogOk, 2},
                                                                        {Client::Ui::PanelDialogYesNo, 4},
                                                                        {Client::Ui::PanelDialogConfirm, 0x10},
                                                                        {Client::Ui::PanelDialogTimed, 1}}};
    for (const auto& [flags, reason] : cases)
    {
        SCOPED_TRACE(flags);
        m_answers.clear();
        ASSERT_EQ(Open(flags), PanelDialogOpening::Opened);
        ASSERT_TRUE(Client::Ui::CancelThePanelDialog(m_dialog, Recorder(false)).HasValue());
        ASSERT_EQ(m_answers.size(), 1u);
        EXPECT_EQ(m_answers[0].second, reason);
        EXPECT_EQ(m_dialog.opened, 0u);
    }
    // Without a function (its opener had none), it closes without asking.
    ASSERT_EQ(Open(Client::Ui::PanelDialogOk, {"x"}, PanelDialogOwner::None), PanelDialogOpening::Opened);
    ASSERT_TRUE(Client::Ui::CancelThePanelDialog(m_dialog, {}).HasValue());
    EXPECT_EQ(m_dialog.opened, 0u);
}

// 0x660830 places the buttons and 0x6605b0 presses them: the click on Confirm and the release answer 8.
TEST_F(PanelDialogTest, TheStepClicksTheConfirmButton)
{
    ASSERT_EQ(Open(Client::Ui::PanelDialogConfirm), PanelDialogOpening::Opened);
    const Client::Ui::Point box = Client::Ui::PlaceThePanelDialog(m_dialog);
    // Height 0x5d: 0x82 − 0x2e = 0x54; the buttons at 0x54 + 0x14 + 45 + 9.
    EXPECT_EQ(box.x, 0xd6);
    EXPECT_EQ(box.y, 0x54);
    const auto& confirm = m_dialog.buttons[Client::Ui::PanelConfirmButton].base;
    EXPECT_EQ(confirm.x, 0x104);
    EXPECT_EQ(confirm.y, 0x54 + 0x14 + 45 + 9);
    EXPECT_EQ(m_dialog.buttons[Client::Ui::PanelCancelButton].base.x, 0x14a);

    const std::int32_t x = confirm.x + 5;
    const std::int32_t y = confirm.y + 5;
    m_leftClick = true;
    ASSERT_TRUE(Client::Ui::StepThePanelDialog(m_dialog, Globals(), x, y, OpenedAt + 10, Recorder()).HasValue());
    EXPECT_EQ(m_mouseOnUi, 1);
    EXPECT_TRUE(m_answers.empty());
    m_leftClick = false;
    m_released = true;
    ASSERT_TRUE(Client::Ui::StepThePanelDialog(m_dialog, Globals(), x, y, OpenedAt + 20, Recorder()).HasValue());
    ASSERT_EQ(m_answers.size(), 1u);
    EXPECT_EQ(m_answers[0].second, 8u);
    EXPECT_EQ(m_sound, Client::Audio::SoundId{0x19});
    EXPECT_EQ(m_dialog.opened, 0u);
}

// 0x66061c: with its own step (+8, 0x6602b0), 0x6605b0 only does the mouse over the box: neither the buttons nor the
// timer (the rest belongs to whoever set it). Closing (0x660350) does not clear the hooks; opening (0x660090) does.
TEST_F(PanelDialogTest, WithItsOwnStepItOnlyTakesTheMouse)
{
    ASSERT_EQ(Open(Client::Ui::PanelDialogConfirm | Client::Ui::PanelDialogTimed), PanelDialogOpening::Opened);
    Client::Ui::HookThePanelDialog(m_dialog, Client::Ui::PanelDialogHooks::GuildPositions);
    static_cast<void>(Client::Ui::PlaceThePanelDialog(m_dialog));
    const auto& confirm = m_dialog.buttons[Client::Ui::PanelConfirmButton].base;
    m_released = true;
    m_pressedButton = confirm.id;
    ASSERT_TRUE(
        Client::Ui::StepThePanelDialog(m_dialog, Globals(), confirm.x + 5, confirm.y + 5, OpenedAt + 6000, Recorder())
            .HasValue());
    EXPECT_EQ(m_mouseOnUi, 1);
    EXPECT_TRUE(m_answers.empty());
    EXPECT_TRUE(m_released);
    EXPECT_NE(m_dialog.opened, 0u);

    ASSERT_TRUE(Client::Ui::CloseThePanelDialog(m_dialog).HasValue());
    EXPECT_EQ(m_dialog.hooks, Client::Ui::PanelDialogHooks::GuildPositions);
    ASSERT_EQ(Open(Client::Ui::PanelDialogOk), PanelDialogOpening::Opened);
    EXPECT_EQ(m_dialog.hooks, Client::Ui::PanelDialogHooks::None);
}

// 0x660580: with the timer (8), past the end it answers 0x20; without it, never.
TEST_F(PanelDialogTest, TheTimerAnswersWhenItRunsOut)
{
    ASSERT_EQ(Open(Client::Ui::PanelDialogConfirm), PanelDialogOpening::Opened);
    ASSERT_TRUE(Client::Ui::StepThePanelDialog(m_dialog, Globals(), 0, 0, OpenedAt + 6000, Recorder()).HasValue());
    EXPECT_TRUE(m_answers.empty());
    ASSERT_TRUE(Client::Ui::CancelThePanelDialog(m_dialog, Recorder()).HasValue());
    m_answers.clear();

    ASSERT_EQ(Open(Client::Ui::PanelDialogConfirm | Client::Ui::PanelDialogTimed), PanelDialogOpening::Opened);
    ASSERT_TRUE(Client::Ui::StepThePanelDialog(m_dialog, Globals(), 0, 0, OpenedAt + 4999, Recorder()).HasValue());
    EXPECT_TRUE(m_answers.empty());
    ASSERT_TRUE(Client::Ui::StepThePanelDialog(m_dialog, Globals(), 0, 0, OpenedAt + 5000, Recorder()).HasValue());
    ASSERT_EQ(m_answers.size(), 1u);
    EXPECT_EQ(m_answers[0].second, 0x20u);
    EXPECT_EQ(m_dialog.opened, 0u);
}

// 0x660350: the text field clears the EDIT or the chat buffer, which MuRet does not open: it stops.
TEST_F(PanelDialogTest, ClosingWithTheTextFieldIsCut)
{
    ASSERT_EQ(Open(Client::Ui::PanelDialogTextField, {"x"}, PanelDialogOwner::None), PanelDialogOpening::Opened);
    EXPECT_FALSE(Client::Ui::CloseThePanelDialog(m_dialog).HasValue());
}
} // namespace
