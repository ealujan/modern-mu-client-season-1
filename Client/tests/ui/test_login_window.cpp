#include "FrontEnd/LoginWindow.h"

#include "Core/TextCodec.h"
#include "FrontEnd/LoginViews.h"
#include "Core/PixelSize.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Platform/IClipboard.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "Ui/NewUi.h"
#include "Ui/Widget.h"
#include "support/AppPrinters.h"
#include "support/RecordingTextDrawer.h"
#include "support/UiInput.h"
#include "support/UiPrinters.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>

using Client::Render::PackedColor;

// Client::FrontEnd::LoginWindow: the account window (0x6415c0, 0x641700, 0x641990 and 0x6418b0, in the step; the
// sender 0x641bf0; CL5.5). Two 10-byte EDITs (0x469e50), the password with asterisks, OK and cancel; Enter or OK
// sends, Esc or cancel cancels, Tab switches field. Only the fixtures' synthetic account and password.
namespace
{
using Client::Core::PixelSize;
using Client::FrontEnd::LayoutLogin;
using Client::FrontEnd::LoginFocus;
using Client::FrontEnd::LoginLayout;
using Client::FrontEnd::LoginRequest;
using Client::FrontEnd::LoginWindow;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Render::Text::FontKind;
using Client::Render::Text::TextColors;
using Client::Tests::ClickAt;
using Client::Tests::PressLeft;
using Client::Tests::RecordedText;
using Client::Tests::TapKey;
using Client::Tests::TypeText;
using Client::Ui::Rect;

constexpr PixelSize Screen640{640, 480};
constexpr PixelSize Screen1024{1024, 768};

Client::Ui::TextureSizes LabSizes()
{
    return Client::Tests::FakeTextureSizes(
        {{0x13, {512, 256}}, {0x14, {256, 32}}, {0x724, {64, 128}}, {0x725, {64, 128}}});
}

// A step with whatever is in `input`; the edges and the text are cleared afterwards.
std::optional<LoginRequest> StepOnce(LoginWindow& window, InputState& input, PixelSize screen = Screen640,
                                     Client::Ui::NewUiTurn turn = {}, Client::Platform::IClipboard* clipboard = nullptr)
{
    std::optional<LoginRequest> request = window.Step(input, screen, std::move(turn), clipboard);
    input.ConsumeEdges();
    return request;
}

// The synthetic account and password, typed with Tab in between.
void TypeBoth(LoginWindow& window, InputState& input)
{
    TypeText(input, "user0001");
    StepOnce(window, input);
    TapKey(input, Key::Tab);
    StepOnce(window, input);
    TypeText(input, "pass0002");
    StepOnce(window, input);
}

// A key with Ctrl held.
void TapWithCtrl(InputState& input, Key key)
{
    Client::Tests::PressKey(input, Key::CtrlLeft);
    TapKey(input, key);
    Client::Tests::ReleaseKey(input, Key::CtrlLeft);
}

int MiddleX(const Rect& rect)
{
    return rect.x + rect.width / 2;
}

int MiddleY(const Rect& rect)
{
    return rect.y + rect.height / 2;
}

class Clipboard final : public Client::Platform::IClipboard
{
public:
    std::optional<std::string> ReadText() override
    {
        return content;
    }
    bool WriteText(std::string_view text) override
    {
        content = std::string(text);
        return true;
    }
    std::optional<std::string> content{};
};

// 0x6415c0: 329 × 245 at ((W − 329) / 2, (H − 245) · 2 / 3); the 156 × 23 fields at (+109, +106) and (+109, +131);
// OK and cancel, 54 × 30, at (+150, +178) and (+211, +178).
TEST(LoginWindowTest, ItIsPlacedInPixels)
{
    const LoginLayout small = LayoutLogin(Screen640);
    EXPECT_EQ(small.window, (Rect{.x = 155, .y = 156, .width = 329, .height = 245}));
    EXPECT_EQ(small.account, (Rect{.x = 264, .y = 262, .width = 156, .height = 23}));
    EXPECT_EQ(small.password, (Rect{.x = 264, .y = 287, .width = 156, .height = 23}));
    EXPECT_EQ(small.ok, (Rect{.x = 305, .y = 334, .width = 54, .height = 30}));
    EXPECT_EQ(small.cancel, (Rect{.x = 366, .y = 334, .width = 54, .height = 30}));

    const LoginLayout large = LayoutLogin(Screen1024);
    EXPECT_EQ(large.window, (Rect{.x = 347, .y = 348, .width = 329, .height = 245}));
}

TEST(LoginWindowTest, TabMovesTheFocus)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;

    TypeBoth(window, input);

    EXPECT_EQ(window.Account().Value(), "user0001");
    EXPECT_EQ(window.Password().Value(), "pass0002");
    EXPECT_EQ(window.Focus(), LoginFocus::Password);
    TapKey(input, Key::Tab);
    StepOnce(window, input);
    EXPECT_EQ(window.Focus(), LoginFocus::Account);
}

// 0x4b4f50: each Tab plays sound 0x19, the turn's click.
TEST(LoginWindowTest, TabPlaysTheTurnsClick)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    int clicks = 0;
    Client::Ui::NewUiTurn turn;
    turn.buttonClicked = [&clicks] { ++clicks; };

    TapKey(input, Key::Tab);
    StepOnce(window, input, Screen640, turn);
    EXPECT_EQ(clicks, 1);
    TypeText(input, "pass0002");
    StepOnce(window, input, Screen640, turn);
    EXPECT_EQ(clicks, 1);
    TapKey(input, Key::Tab);
    StepOnce(window, input, Screen640, turn);

    EXPECT_EQ(clicks, 2);
}

// 0x469370: the focus goes with EM_SETSEL(0, −1), so what is typed next replaces the whole field.
TEST(LoginWindowTest, FocusingAFieldSelectsAllOfIt)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);

    TapKey(input, Key::Tab);
    StepOnce(window, input);

    ASSERT_EQ(window.Focus(), LoginFocus::Account);
    EXPECT_TRUE(window.Account().AllSelected());
    TypeText(input, "u");
    StepOnce(window, input);
    EXPECT_EQ(window.Account().Value(), "u");
    EXPECT_EQ(window.Password().Value(), "pass0002");
}

// 0x643560 opens the window again with 0x469370 on the password after a bad password: what is typed replaces the
// rejected one.
TEST(LoginWindowTest, FocusOnThePasswordReplacesTheRejectedOne)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    TapKey(input, Key::Enter);
    ASSERT_TRUE(StepOnce(window, input).has_value());

    window.Open();
    window.FocusOn(LoginFocus::Password);
    EXPECT_EQ(window.Password().Size(), 0u);
    TypeText(input, "pass0003");
    StepOnce(window, input);

    EXPECT_EQ(window.Account().Value(), "user0001");
    EXPECT_EQ(window.Password().Value(), "pass0003");
}

// 0x6418e1: a click on a field gives it the focus (DAT_077f3b70) with 0x469370.
TEST(LoginWindowTest, AClickOnAFieldFocusesItAndSelectsAllOfIt)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    const LoginLayout layout = LayoutLogin(Screen640);
    InputState input;
    TypeBoth(window, input);
    ClickAt(input, MiddleX(layout.account), MiddleY(layout.account));
    StepOnce(window, input);

    EXPECT_EQ(window.Focus(), LoginFocus::Account);
    EXPECT_TRUE(window.Account().AllSelected());

    ClickAt(input, MiddleX(layout.password), MiddleY(layout.password));
    StepOnce(window, input);

    EXPECT_EQ(window.Focus(), LoginFocus::Password);
    EXPECT_TRUE(window.Password().AllSelected());
}

// 0x641830, the show of the F1 00: it writes neither the fields nor the focus.
TEST(LoginWindowTest, OpeningKeepsTheFieldsAndTheFocus)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    window.Close();

    window.Open();

    EXPECT_TRUE(window.IsOpen());
    EXPECT_EQ(window.Account().Value(), "user0001");
    EXPECT_EQ(window.Password().Value(), "pass0002");
    EXPECT_EQ(window.Focus(), LoginFocus::Password);
    EXPECT_FALSE(window.Password().AllSelected());
}

// 0x641667..0x6416cf: the build empties both EDITs (0x4694c0) and leaves the focus on the account (0x469450(0)),
// closed until the F1 00.
TEST(LoginWindowTest, ArmingEmptiesBothFieldsAndFocusesTheAccount)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);

    window.Arm();

    EXPECT_FALSE(window.IsOpen());
    EXPECT_EQ(window.Account().Size(), 0u);
    EXPECT_EQ(window.Password().Size(), 0u);
    EXPECT_EQ(window.Focus(), LoginFocus::Account);
}

// 0x641682..0x6416bb: the build writes the saved account (0x57630a0) in the account's EDIT and nothing in the
// password's (0x4694c0) and, with a saved account, passes the focus to the password (0x469370(1), DAT_077f3b70 = 1).
TEST(LoginWindowTest, ArmingWritesTheSavedAccountAndFocusesThePassword)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);

    window.Arm("user0003");

    EXPECT_FALSE(window.IsOpen());
    EXPECT_EQ(window.Account().Value(), "user0003");
    EXPECT_EQ(window.Password().Size(), 0u);
    EXPECT_EQ(window.Focus(), LoginFocus::Password);
    window.Open();
    TypeText(input, "pass0004");
    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> request = StepOnce(window, input);
    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->kind, LoginRequest::Kind::Submit);
    EXPECT_TRUE(request->credentials.account == "user0003");
    EXPECT_TRUE(request->credentials.password == "pass0004");
}

// The EDITs have no filter (+0x4c at 0, 0x45a210): they take every WM_CHAR of the code page, a byte per letter, and
// EM_LIMITTEXT counts those bytes.
TEST(LoginWindowTest, TheFieldsTakeTheLettersOfTheCodePage)
{
    // Eleven letters with their accents, in the UTF-8 the text input brings, and the first ten in the code page.
    constexpr std::string_view typedAccount = "\xc3\xb1"
                                              "and\xc3\xba\xc3\xb1"
                                              "and\xc3\xba\xc3\xb1";
    constexpr std::string_view accountBytes = "\xf1"
                                              "and\xfa\xf1"
                                              "and\xfa";
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;

    TypeText(input, std::string(typedAccount));
    StepOnce(window, input);
    TapKey(input, Key::Tab);
    StepOnce(window, input);
    TypeText(input, "cl\xc3\xa1ve");
    StepOnce(window, input);

    EXPECT_TRUE(window.Account().Encoded() == accountBytes);
    EXPECT_TRUE(window.Password().Encoded() == "cl\xe1ve");
    EXPECT_EQ(window.Password().Shown(), "*****");
}

TEST(LoginWindowTest, BackspaceErasesInTheFocusedField)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);

    TapKey(input, Key::Backspace);
    StepOnce(window, input);

    EXPECT_EQ(window.Account().Value(), "user0001");
    EXPECT_EQ(window.Password().Value(), "pass000");
}

// What is typed in a step goes in the order it arrived, like the WM_CHAR to the focused EDIT: what comes before a Tab
// stays in the account and what comes after in the password, even if they arrive together (a burst, or a password
// manager's auto-type). And the Enter of the same step sends both.
TEST(LoginWindowTest, WhatIsTypedAroundATabKeepsItsField)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "user0001");
    TapKey(input, Key::Tab);
    TypeText(input, "pass0002");
    TapKey(input, Key::Enter);

    const std::optional<LoginRequest> request = StepOnce(window, input);

    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->kind, LoginRequest::Kind::Submit);
    EXPECT_TRUE(request->credentials.account == "user0001");
    EXPECT_TRUE(request->credentials.password == "pass0002");
}

// A Backspace before the typed text, in the same step, erases before adding.
TEST(LoginWindowTest, ABackspaceBeforeTheTextErasesFirst)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "user0002");
    StepOnce(window, input);

    TapKey(input, Key::Backspace);
    TypeText(input, "1");
    StepOnce(window, input);

    EXPECT_EQ(window.Account().Value(), "user0001");
}

// A held Backspace erases one per keyboard repeat, like the Windows EDIT with its repeated WM_KEYDOWN.
TEST(LoginWindowTest, AHeldBackspaceRepeats)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "user0001");
    StepOnce(window, input);

    Client::Tests::PressKey(input, Key::Backspace);
    for (int repeat = 0; repeat < 2; ++repeat)
    {
        input.Apply(Client::Input::InputEvent{
            .kind = Client::Input::InputEvent::Kind::KeyDown, .key = Key::Backspace, .repeat = true});
    }
    StepOnce(window, input);

    EXPECT_EQ(window.Account().Value(), "user0");
}

// The fields are the Windows EDIT: the arrows, Home and Delete edit inside the text.
TEST(LoginWindowTest, TheEditingKeysWorkInsideTheText)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "ser0002");
    StepOnce(window, input);

    TapKey(input, Key::Home);
    TypeText(input, "u");
    TapKey(input, Key::End);
    TapKey(input, Key::Left);
    TapKey(input, Key::Delete);
    TypeText(input, "1");
    StepOnce(window, input);

    EXPECT_EQ(window.Account().Value(), "user0001");
}

// Ctrl+C and Ctrl+X take the account's selection; the password's EDIT has ES_PASSWORD (0x469e7e), which takes neither.
TEST(LoginWindowTest, ThePasswordIsNeitherCopiedNorCut)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    Clipboard clipboard;
    window.FocusOn(LoginFocus::Password);

    TapWithCtrl(input, Key::C);
    TapWithCtrl(input, Key::X);
    StepOnce(window, input, Screen640, {}, &clipboard);

    EXPECT_FALSE(clipboard.content.has_value());
    EXPECT_EQ(window.Password().Value(), "pass0002");

    window.FocusOn(LoginFocus::Account);
    TapWithCtrl(input, Key::C);
    StepOnce(window, input, Screen640, {}, &clipboard);

    EXPECT_EQ(clipboard.content, std::optional<std::string>{"user0001"});
}

// Ctrl+V goes to the focused EDIT, up to its 10 bytes (EM_LIMITTEXT, 0x469e5d).
TEST(LoginWindowTest, PastingFillsTheFocusedFieldUpToItsLimit)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    Clipboard clipboard;
    clipboard.content = "user0001234567";

    TapWithCtrl(input, Key::V);
    StepOnce(window, input, Screen640, {}, &clipboard);

    EXPECT_EQ(window.Account().Value(), "user000123");
    EXPECT_EQ(window.Password().Size(), 0u);
}

TEST(LoginWindowTest, EnterWithBothFieldsSubmits)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);

    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> request = StepOnce(window, input);

    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->kind, LoginRequest::Kind::Submit);
    EXPECT_EQ(request->credentials.account, "user0001");
    EXPECT_EQ(request->credentials.password, "pass0002");
    // The sender closes the top window before sending (0x641bf0).
    EXPECT_FALSE(window.IsOpen());
}

// The credentials are what the login packet carries: the bytes of the typed letters.
TEST(LoginWindowTest, TheSubmittedCredentialsAreTheBytesOfTheTypedAccents)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "NIÑº");
    StepOnce(window, input);
    TapKey(input, Key::Tab);
    StepOnce(window, input);
    TypeText(input, "CAFÉ»");
    StepOnce(window, input);

    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> request = StepOnce(window, input);

    ASSERT_TRUE(request.has_value());
    EXPECT_TRUE(request->credentials.account == "NI\xd1\xba");
    EXPECT_TRUE(request->credentials.password == "CAF\xc9\xbb");
}

TEST(LoginWindowTest, TheCredentialsAreInTheServersEncoding)
{
    LoginWindow window(LabSizes(), nullptr);
    window.SetEncoding(Client::Core::TextEncoding::Windows1251);
    window.Arm("Жук");
    window.Open();
    InputState input;
    TypeText(input, "ж");
    StepOnce(window, input);

    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> request = StepOnce(window, input);

    ASSERT_TRUE(request.has_value());
    EXPECT_TRUE(request->credentials.account == "\xc6\xf3\xea");
    EXPECT_TRUE(request->credentials.password == "\xe6");
}

// 0x641bf0: with an empty account, notice 0x64; with an empty password, 0x65. Nothing goes out.
TEST(LoginWindowTest, EnterWithAnEmptyFieldDoesNotSubmit)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> noAccount = StepOnce(window, input);
    ASSERT_TRUE(noAccount.has_value());
    EXPECT_EQ(noAccount->kind, LoginRequest::Kind::EmptyAccount);
    EXPECT_FALSE(window.IsOpen());

    window.Open();
    TypeText(input, "user0001");
    StepOnce(window, input);
    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> noPassword = StepOnce(window, input);
    ASSERT_TRUE(noPassword.has_value());
    EXPECT_EQ(noPassword->kind, LoginRequest::Kind::EmptyPassword);
    EXPECT_TRUE(noPassword->credentials.password.empty());
}

// 0x641bf0 only reads the EDITs and the account stays for the next show; the password does not (ADR 0033): the request
// has it, and the field is empty.
TEST(LoginWindowTest, SubmittingEmptiesThePasswordAndKeepsTheAccount)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> request = StepOnce(window, input);

    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->credentials.password, "pass0002");
    EXPECT_EQ(window.Password().Size(), 0u);
    EXPECT_EQ(window.Account().Value(), "user0001");
}

// 0x6418b0 reads Enter and Esc if the mouse's byte +0x31 (0x640850) is 0, and nothing turns it on: only its init
// (0x640926) writes it, with 0. With the mouse button down, Enter sends anyway, and Esc cancels.
TEST(LoginWindowTest, EnterAndEscWorkWithTheMouseHeld)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    Client::Tests::MoveMouse(input, 5, 5);
    PressLeft(input);
    StepOnce(window, input);

    TapKey(input, Key::Enter);
    const std::optional<LoginRequest> sent = StepOnce(window, input);
    ASSERT_TRUE(sent.has_value());
    EXPECT_EQ(sent->kind, LoginRequest::Kind::Submit);

    window.Open();
    TapKey(input, Key::Escape);
    const std::optional<LoginRequest> cancelled = StepOnce(window, input);
    ASSERT_TRUE(cancelled.has_value());
    EXPECT_EQ(cancelled->kind, LoginRequest::Kind::Cancel);
}

// 0x642810, the cancel, does not touch the EDITs: with the button or with Esc, both fields stay.
TEST(LoginWindowTest, CancellingKeepsBothFields)
{
    const LoginLayout layout = LayoutLogin(Screen640);
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    ClickAt(input, MiddleX(layout.cancel), MiddleY(layout.cancel));
    ASSERT_TRUE(StepOnce(window, input).has_value());
    EXPECT_EQ(window.Password().Value(), "pass0002");
    EXPECT_EQ(window.Account().Value(), "user0001");

    window.Open();
    TapKey(input, Key::Escape);
    ASSERT_TRUE(StepOnce(window, input).has_value());
    EXPECT_EQ(window.Password().Value(), "pass0002");
    EXPECT_EQ(window.Account().Value(), "user0001");
}

// Closed from outside (by the scene, when the session stops waiting for the account or leaves), the EDITs keep what
// they had: only the build writes them.
TEST(LoginWindowTest, ClosingItKeepsBothFields)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);

    window.Close();

    EXPECT_FALSE(window.IsOpen());
    EXPECT_EQ(window.Password().Value(), "pass0002");
    EXPECT_EQ(window.Account().Value(), "user0001");
}

// With an empty account, the sender does not touch the fields (0x641bf0): the password stays for when the OK of
// notice 0x64 opens the account again.
TEST(LoginWindowTest, AnEmptyAccountKeepsThePassword)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    window.FocusOn(LoginFocus::Password);
    InputState input;
    TypeText(input, "pass0002");
    TapKey(input, Key::Enter);

    const std::optional<LoginRequest> request = StepOnce(window, input);

    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->kind, LoginRequest::Kind::EmptyAccount);
    EXPECT_EQ(window.Password().Size(), 8u);
}

// What was pressed before closing does not count on reopening: releasing over OK is not a click.
TEST(LoginWindowTest, ReopeningForgetsAPress)
{
    const LoginLayout layout = LayoutLogin(Screen640);
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    Client::Tests::MoveMouse(input, MiddleX(layout.ok), MiddleY(layout.ok));
    PressLeft(input);
    StepOnce(window, input);
    window.Close();
    window.Open();

    Client::Tests::ReleaseLeft(input);

    EXPECT_EQ(StepOnce(window, input), std::nullopt);
    EXPECT_TRUE(window.IsOpen());
}

TEST(LoginWindowTest, OkSubmitsAndCancelCancels)
{
    const LoginLayout layout = LayoutLogin(Screen640);
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    ClickAt(input, MiddleX(layout.ok), MiddleY(layout.ok));
    const std::optional<LoginRequest> ok = StepOnce(window, input);
    ASSERT_TRUE(ok.has_value());
    EXPECT_EQ(ok->kind, LoginRequest::Kind::Submit);

    window.Open();
    ClickAt(input, MiddleX(layout.cancel), MiddleY(layout.cancel));
    const std::optional<LoginRequest> cancel = StepOnce(window, input);
    ASSERT_TRUE(cancel.has_value());
    EXPECT_EQ(cancel->kind, LoginRequest::Kind::Cancel);
    EXPECT_FALSE(window.IsOpen());
}

TEST(LoginWindowTest, EscCancels)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TapKey(input, Key::Escape);

    const std::optional<LoginRequest> cancel = StepOnce(window, input);

    ASSERT_TRUE(cancel.has_value());
    EXPECT_EQ(cancel->kind, LoginRequest::Kind::Cancel);
}

// A turn without the keys (the options panel open over the login): the keyboard does not reach the window.
Client::Ui::NewUiTurn WithoutTheKeys()
{
    Client::Ui::NewUiTurn turn;
    turn.keys = false;
    return turn;
}

TEST(LoginWindowTest, WithoutTheKeysWhatIsTypedReachesNoField)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "user0001");

    StepOnce(window, input, Screen640, WithoutTheKeys());

    EXPECT_EQ(window.Account().Value(), "");
}

TEST(LoginWindowTest, WithoutTheKeysEnterDoesNotSubmit)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    TapKey(input, Key::Enter);

    EXPECT_EQ(StepOnce(window, input, Screen640, WithoutTheKeys()), std::nullopt);
    EXPECT_TRUE(window.IsOpen());
}

TEST(LoginWindowTest, WithoutTheKeysEscDoesNotCancel)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TapKey(input, Key::Escape);

    EXPECT_EQ(StepOnce(window, input, Screen640, WithoutTheKeys()), std::nullopt);
    EXPECT_TRUE(window.IsOpen());
}

TEST(LoginWindowTest, WithoutTheKeysOkStillSubmits)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    const Rect ok = LayoutLogin(Screen640).ok;
    ClickAt(input, MiddleX(ok), MiddleY(ok));

    const std::optional<LoginRequest> request = StepOnce(window, input, Screen640, WithoutTheKeys());

    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->kind, LoginRequest::Kind::Submit);
}

TEST(LoginWindowTest, AClosedWindowTakesNothing)
{
    LoginWindow window(LabSizes(), nullptr);
    InputState input;
    TypeText(input, "user0001");
    TapKey(input, Key::Enter);

    EXPECT_EQ(StepOnce(window, input), std::nullopt);
    EXPECT_EQ(window.Account().Value(), "");
}

// Through UiPrinters.h.
TEST(LoginWindowTest, ARequestPrintsNoCredentials)
{
    const LoginRequest request{.kind = LoginRequest::Kind::Submit, .credentials = {"user0001", "pass0002"}};

    const std::string printed = ::testing::PrintToString(request);

    EXPECT_EQ(printed.find("user0001"), std::string::npos);
    EXPECT_EQ(printed.find("pass0002"), std::string::npos);
}
} // namespace
