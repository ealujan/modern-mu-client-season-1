#pragma once

#include "FrontEnd/Credentials.h"
#include "FrontEnd/LoginViews.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Input/TextInputEvent.h"
#include "Render/TextureSlot.h"
#include "Ui/Button.h"
#include "Ui/NewUi.h"
#include "Ui/OldControls.h"
#include "Ui/TextField.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Platform
{
class IClipboard;
} // namespace Client::Platform

namespace Client::Ui
{
struct OldWindowDrawContext;
} // namespace Client::Ui

// The account window (CL5.5; 06 § El login): 0x6415c0 builds it, 0x641700 places it, 0x641990 draws it
// and 0x6418b0 handles it; the sender is 0x641bf0. The GameServer's F1 00 opens it (0x4c1e20). Two
// 10-byte fields, the account and the password, OK and cancel. The fields are the old windows' EDIT
// (0x469e50 prepares the pair of 0x57634fc; Ui::OldEdit). A click on a field gives it the focus; Tab
// passes it to the other; OK or Enter sends; cancel or Esc cancels. What is typed and the editing keys go
// in the order they arrived (InputState::TextInputEvents), like the messages to the focused EDIT. It is
// handled in the step (Q-C81). *Static*.
//
// What it sends never goes to the log: the request carries the account and the password, and its PrintTo
// in the tests (tests/support/UiPrinters.h) writes the lengths.
namespace Client::FrontEnd
{
// The fields (login_me, slot 0x14) the account and password fields are drawn from.
inline constexpr Render::TextureSlot FieldSlot{0x14};

// What the player asked for in a step. The window is already closed: the sender closes the top one before
// checking the fields (0x641bf0). Nothing but the build writes the fields: they keep what they had, except that a
// Submit takes the password out of its field.
struct LoginRequest
{
    enum class Kind : std::uint8_t
    {
        // Both fields filled: the login.
        Submit,
        // Notice 0x64.
        EmptyAccount,
        // Notice 0x65.
        EmptyPassword,
        // Cancel or Esc: 0x642810 closes the GameServer and goes back to the list.
        Cancel,
    };

    Kind kind = Kind::Cancel;
    // Only with Submit.
    FrontEnd::Credentials credentials;
};

// Where each thing goes, in pixels with y from the top.
struct LoginLayout
{
    Ui::Rect window;
    Ui::Rect account;
    Ui::Rect password;
    Ui::Rect ok;
    Ui::Rect cancel;
};

// 0x641700: 329 × 245 at ((W − 329) / 2, (H − 245) · 2 / 3); the 156 × 23 fields at (+109,
// +106) and (+109, +131); OK and cancel of 54 × 30 at (+150, +178) and (+211, +178).
[[nodiscard]] GAME_API LoginLayout LayoutLogin(Core::PixelSize screen);
// The same from the window's corner, which is all the original's rule decides: a document places its pieces at these
// offsets from the anchor it is given.
[[nodiscard]] GAME_API LoginLayout LayoutLoginAt(int left, int top);

class GAME_API LoginWindow final : public Ui::NewUiWindow
{
public:
    // `texts` can be nullptr (no labels) and has to outlive the window.
    LoginWindow(Ui::TextureSizes sizes, const Tables::TextTable* texts);

    // 0x6415c0, the build on entering the login: closed, the focus on the account (0x469450(0)), `savedAccount`
    // (0x57630a0) in the account's EDIT and nothing in the password's (0x4694c0); with a saved account, the focus
    // passes to the password (0x469370(1)). `savedAccount` goes in as its bytes, without the EDIT's limit.
    void Arm(std::string_view savedAccount = {});
    // 0x4c1e20 with the F1 00 (0x641830): shows it. The fields and the focus stay as they were.
    void Open();
    // 0x469370, from the OK of a notice (0x643560), a click on the field (0x6418e1) and Tab (0x4b4f80): the focus
    // and EM_SETSEL(0, −1), all of it selected.
    void FocusOn(LoginFocus focus);
    // Closes from outside (the scene, when the session stops waiting for the account or leaves). The fields stay:
    // the show (0x641830) and the cancel (0x642810) only read them. The sender (0x641bf0) leaves the password empty
    // once it hands it over, which the original does not (ADR 0033); the account stays.
    void Close() override;
    [[nodiscard]] bool IsOpen() const override;
    // The window (`window` of LayoutLogin).
    [[nodiscard]] Ui::Rect Bounds(Core::PixelSize screen) const override;
    [[nodiscard]] LoginFocus Focus() const;
    // The top title (0x641990): text 460 or 461 with the group and the number, already built.
    void SetTitle(std::string title);

    [[nodiscard]] const Ui::TextField& Account() const;
    [[nodiscard]] const Ui::TextField& Password() const;
    // The two EDITs, for what draws a view of them (their text stays the field's: the password shows its asterisks).
    [[nodiscard]] const Ui::OldEdit& AccountEdit() const;
    [[nodiscard]] const Ui::OldEdit& PasswordEdit() const;

    // Where the window's document puts each place (window, account, password, ok and cancel), which the clicks and
    // Bounds read; the original's boxes where it has none.
    void SetZones(Ui::WindowZones zones);

    // 0x6418b0 in the step, with what was typed since the previous step. Typing goes in with or without the UI
    // focus; clicks, Enter and Esc, only with it. Without the turn's keys, neither typing nor Enter nor Esc goes in.
    // Tab plays the turn's click (sound 0x19, 0x4b4f50). `clipboard` is for the EDITs' Ctrl+V, C and X.
    std::optional<LoginRequest> Step(const Input::InputState& input, Core::PixelSize screen, Ui::NewUiTurn turn = {},
                                     Platform::IClipboard* clipboard = nullptr);
    // 0x641990's reads and writes, in their order, without drawing: the two EDITs with 0x468320 (0x469350, at 0x6419d2:
    // each one's draw count, the caret's height, the first column in view) and the labels leaving the DC's font at
    // 0x5763560 with the colors in white and 0 (0x641a7a..0x641a9b). The EDITs measure with the font the DC has
    // (`context.dcFont`). The window is open.
    [[nodiscard]] LoginView View(const Ui::OldWindowDrawContext& context, Core::PixelSize screen);
    // The fill and LoginDrawing's draw, until the document draws it (front end Task 4).
    void Draw(const Ui::OldWindowDrawContext& context, Core::PixelSize screen);

private:
    [[nodiscard]] Ui::OldEdit& Focused();
    // In order: the text to the focused EDIT, Tab to the other field and the editing keys to the EDIT. Enter is the
    // window's.
    void TypeInOrder(std::span<const Input::TextInputEvent> events, const Ui::NewUiTurn& turn,
                     Platform::IClipboard* clipboard);
    void Place(Core::PixelSize screen);
    LoginRequest Send();
    LoginRequest Cancel();

    Ui::TextureSizes m_sizes;
    const Tables::TextTable* m_texts;
    bool m_open = false;
    // 0x77f3b70, and the EDIT with the Windows focus.
    LoginFocus m_focus = LoginFocus::Account;
    Ui::OldEdit m_account;
    Ui::OldEdit m_password;
    Ui::Button m_ok;
    Ui::Button m_cancel;
    std::string m_title;
    LoginLayout m_layout;
    Ui::WindowZones m_zones;
};
} // namespace Client::FrontEnd
