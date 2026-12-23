#include "FrontEnd/LoginWindow.h"

#include "FrontEnd/LoginViews.h"
#include "Core/PixelSize.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Platform/IClipboard.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/PackedColor.h"
#include "Ui/NewUi.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"
#include "support/AppPrinters.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/UiInput.h"
#include "support/UiPrinters.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
// Two cycles of the EDIT's 24 draws (0x4684bc).
constexpr int RepeatedDrawCount = 48;
// 0x469e50.
constexpr PackedColor EditText{0xffd2e6ffu};
constexpr PackedColor EditBackground{0x002d2d2du};
// 0x468320: the caret's column, with the text's ink in the EDIT's background over 0xffc8c8c8.
constexpr TextColors CaretColors{.text = EditBackground, .background = PackedColor{0xffc8c8c8u}};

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

// A draw as the login scene asks for it: the DC with the bold font the notices leave (0x554830).
struct Drawing
{
    Client::Render::SpriteBatch batch;
    Client::Tests::RecordingTextDrawer text{batch};
    FontKind dcFont = FontKind::Bold;
    TextColors colors{};
};

void DrawOnce(LoginWindow& window, Drawing& drawing, PixelSize screen = Screen640)
{
    drawing.batch.Begin(screen);
    drawing.text.texts.clear();
    window.Draw(
        Client::Ui::OldWindowDrawContext{
            .sprites = drawing.batch, .text = drawing.text, .dcFont = drawing.dcFont, .textColors = drawing.colors},
        screen);
}

bool IsTheCaret(const RecordedText& recorded)
{
    return recorded.columns == 1 && recorded.style.colors == CaretColors;
}

bool DrewACaret(const Drawing& drawing)
{
    return std::ranges::any_of(drawing.text.texts, IsTheCaret);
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

    EXPECT_TRUE(window.Account().Value() == accountBytes);
    EXPECT_TRUE(window.Password().Value() == "cl\xe1ve");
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

// 0x641990: the two EDITs with 0x468320 (0x6419d2), each at its field's corner plus 6 pixels (0x641756..0x6417ec)
// with the text 3 pixels inside, in 0xffd2e6ff, and the password with one asterisk per byte, never with what was
// typed; then labels 450 and 451 at (+30, +113) and (+30, +139) and the title at (+111, +80), with the font
// DAT_05763560 in white.
TEST(LoginWindowTest, ThePasswordIsDrawnAsStars)
{
    const auto texts = Client::Tests::MakeTextTable({{450, "Account"}, {451, "Password"}});
    LoginWindow window(LabSizes(), &texts);
    window.Open();
    window.SetTitle("Title");
    InputState input;
    TypeBoth(window, input);
    Drawing drawing;

    DrawOnce(window, drawing);

    std::vector<std::string> drawn;
    for (const RecordedText& recorded : drawing.text.texts)
    {
        drawn.push_back(recorded.text);
        EXPECT_EQ(recorded.text.find("pass0002"), std::string::npos);
    }
    ASSERT_EQ(drawn, (std::vector<std::string>{"user0001", "********", "Account", "Password", "Title"}));
    const std::vector<RecordedText>& recorded = drawing.text.texts;
    EXPECT_TRUE(recorded[0].pixelPosition);
    EXPECT_EQ(recorded[0].x, 273);
    EXPECT_EQ(recorded[0].y, 268);
    EXPECT_EQ(recorded[0].columns, 48);
    EXPECT_EQ(recorded[0].style.colors, (TextColors{.text = EditText}));
    EXPECT_EQ(recorded[1].x, 273);
    EXPECT_EQ(recorded[1].y, 293);
    EXPECT_EQ(recorded[1].style.colors, (TextColors{.text = EditText}));
    EXPECT_EQ(recorded[2].x, 185);
    EXPECT_EQ(recorded[2].y, 269);
    EXPECT_EQ(recorded[2].style.font, FontKind::OtherFace12);
    EXPECT_EQ(recorded[2].style.colors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(recorded[3].y, 295);
    EXPECT_EQ(recorded[4].x, 266);
    EXPECT_EQ(recorded[4].y, 236);
}

// 0x641756..0x6417ec: the EDIT's corner is the field's pixel plus 6, taken to 640 × 480 with a truncation, and
// 0x468320 takes it back to pixels with another.
TEST(LoginWindowTest, TheFieldsFollowTheWindowAtAnotherResolution)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "user0001");
    StepOnce(window, input, Screen1024);
    Drawing drawing;

    DrawOnce(window, drawing, Screen1024);

    // The field at (456, 454): 462 / 1.6 truncates to 288, and 288 · 1.6 to 460; 460 / 1.6 to 287, and back to 459.
    ASSERT_FALSE(drawing.text.texts.empty());
    EXPECT_EQ(drawing.text.texts[0].text, "user0001");
    EXPECT_EQ(drawing.text.texts[0].x, 463);
    EXPECT_EQ(drawing.text.texts[0].y, 459);
}

// 0x641a7a..0x641a9b: the labels leave the DC with DAT_05763560 and 0x6c8e5c and 0x6c8e64 in white and 0.
TEST(LoginWindowTest, TheLabelsLeaveTheirFontAndColors)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    Drawing drawing;
    drawing.colors = TextColors{.text = PackedColor{0xff0000ffu}, .background = PackedColor{0xff000000u}};

    DrawOnce(window, drawing);

    EXPECT_EQ(drawing.dcFont, FontKind::OtherFace12);
    EXPECT_EQ(drawing.colors, (TextColors{.text = PackedColor{0xffffffffu}}));
}

// 0x468320: the selection of the EDIT with the focus goes over 0xff969696.
TEST(LoginWindowTest, TheFocusedSelectionIsDrawnOverItsBand)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeBoth(window, input);
    window.FocusOn(LoginFocus::Account);
    Drawing drawing;

    DrawOnce(window, drawing);

    ASSERT_GE(drawing.text.texts.size(), 2u);
    EXPECT_EQ(drawing.text.texts[0].text, "user0001");
    EXPECT_EQ(drawing.text.texts[0].style.colors,
              (TextColors{.text = EditText, .background = PackedColor{0xff969696u}}));
    EXPECT_EQ(drawing.text.texts[1].text, "********");
    EXPECT_EQ(drawing.text.texts[1].style.colors, (TextColors{.text = EditText}));
}

// 0x4684bc..0x4684e4: the caret of the EDIT with the focus shows while +0x80 % 24 is below 12, and each draw adds one.
TEST(LoginWindowTest, TheCaretBlinksEveryTwelveDraws)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    InputState input;
    TypeText(input, "user0001");
    TapKey(input, Key::Home);
    StepOnce(window, input);
    Drawing drawing;

    std::vector<bool> carets;
    for (int draw = 0; draw < RepeatedDrawCount; ++draw)
    {
        DrawOnce(window, drawing);
        carets.push_back(DrewACaret(drawing));
    }

    std::vector<bool> expected;
    for (int draw = 0; draw < RepeatedDrawCount; ++draw)
    {
        expected.push_back(draw % 24 < 12);
    }
    EXPECT_EQ(carets, expected);
}

// 0x641990's active selector calls 0x469350 → 0x468320: its caret is a column of the bitmap, never the "_" glyph of
// the legacy path 0x553ae0. An empty EDIT's bitmap is 3 pixels wide and the caret's column, the fourth, is outside.
TEST(LoginWindowTest, EmptyFieldsDoNotEmitACaretGlyph)
{
    for (const auto focus : {LoginFocus::Account, LoginFocus::Password})
    {
        LoginWindow window(LabSizes(), nullptr);
        window.Open();
        window.FocusOn(focus);
        Drawing drawing;
        for (int draw = 0; draw < RepeatedDrawCount; ++draw)
        {
            DrawOnce(window, drawing);

            ASSERT_TRUE(drawing.text.texts.empty());
        }
    }
}

TEST(LoginWindowTest, EditingPreservesLiteralUnderscoresWithoutAddingACaretGlyph)
{
    for (const std::string_view account : {"user_01", "user_", "_"})
    {
        LoginWindow window(LabSizes(), nullptr);
        window.Open();
        InputState input;
        TypeText(input, std::string(account));
        StepOnce(window, input);
        TapKey(input, Key::Tab);
        StepOnce(window, input);
        TypeText(input, "_");
        StepOnce(window, input);
        Drawing drawing;

        for (const auto focus : {LoginFocus::Password, LoginFocus::Account})
        {
            ASSERT_EQ(window.Focus(), focus);
            for (int draw = 0; draw < RepeatedDrawCount; ++draw)
            {
                DrawOnce(window, drawing);

                ASSERT_EQ(drawing.text.texts.size(), 2u);
                EXPECT_EQ(drawing.text.texts[0].text, account);
                EXPECT_EQ(drawing.text.texts[1].text, "*");
            }
            TapKey(input, Key::Tab);
            StepOnce(window, input);
        }
    }
}

// The batch arrives with the additive blend (Q-C80): the window sets the normal one. The background, the two fields
// and the two buttons are images, before the EDITs and the texts.
TEST(LoginWindowTest, ItDrawsWithTheNormalBlend)
{
    LoginWindow window(LabSizes(), nullptr);
    window.Open();
    Drawing drawing;
    drawing.batch.Begin(Screen640);
    drawing.batch.SetBlend(Client::Render::BlendMode::Additive);

    window.Draw(
        Client::Ui::OldWindowDrawContext{
            .sprites = drawing.batch, .text = drawing.text, .dcFont = drawing.dcFont, .textColors = drawing.colors},
        Screen640);

    const auto& commands = drawing.batch.Commands();
    ASSERT_FALSE(commands.empty());
    EXPECT_EQ(commands.front().blend, Client::Render::BlendMode::Alpha);
    ASSERT_GE(commands.size(), 4u);
    EXPECT_EQ(commands[0].texture, Client::Render::TextureSlot{0x13});
    EXPECT_EQ(commands[1].texture, Client::Render::TextureSlot{0x14});
    EXPECT_EQ(commands[2].texture, Client::Render::TextureSlot{0x724});
    EXPECT_EQ(commands[3].texture, Client::Render::TextureSlot{0x725});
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
