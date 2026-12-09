#include "FrontEnd/LoginWindow.h"

#include "FrontEnd/Credentials.h"
#include "Core/PixelSize.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Input/TextInputEvent.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditInput.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/TextField.h"
#include "Ui/SpikeSwitch.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::FrontEnd
{
namespace
{
// 0x6415c0: the background (login_back, slot 0x13), the fields (login_me, 0x14) and the buttons of 0x61ccb0
// (message_ok_b_all, 0x724, and loding_cancel_b_all, 0x725), of three frames.
constexpr Render::TextureSlot BackgroundSlot = Assets::TextureSlots::LoginBack;
constexpr Render::TextureSlot FieldSlot{0x14};
constexpr Render::TextureSlot OkSlot = Assets::TextureSlots::OkButton;
constexpr Render::TextureSlot CancelSlot = Assets::TextureSlots::CancelButton;
constexpr int Width = 329;
constexpr int Height = 245;
constexpr int FieldLeft = 109;
constexpr int AccountTop = 106;
constexpr int PasswordTop = 131;
constexpr int FieldWidth = 156;
constexpr int FieldHeight = 23;
constexpr int ButtonsTop = 178;
constexpr int OkLeft = 150;
constexpr int CancelLeft = 211;
constexpr int ButtonWidth = 54;
constexpr int ButtonHeight = 30;

// 0x469e50: the two EDITs, 100 × 14 in 640 × 480, with the text in 0xffd2e6ff over 0x002d2d2d.
constexpr int EditWidth = 100;
constexpr int EditHeight = 14;
constexpr Render::PackedColor EditTextColor{0xffd2e6ff};
constexpr Render::PackedColor EditBackgroundColor{0x002d2d2d};
// 0x641756..0x6417ec: each EDIT at its field's corner plus 6 pixels, taken to 640 × 480.
constexpr int EditInset = 6;

// 0x641990: labels 450 and 451 at (+30, +113) and (+30, +139); the title at (+111, +80).
constexpr std::size_t AccountLabelText = 450;
constexpr std::size_t PasswordLabelText = 451;
constexpr int LabelLeft = 30;
constexpr int AccountLabelTop = 113;
constexpr int PasswordLabelTop = 139;
constexpr int TitleLeft = 111;
constexpr int TitleTop = 80;

// 0x641a7a..0x641a9b: the labels with DAT_05763560, in white and without a background.
constexpr Render::Text::TextStyle LabelStyle{Render::Text::FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};

// Without a filter (+0x4c at 0, 0x45a210): every WM_CHAR of the code page goes in.
Ui::OldEdit CredentialEdit(bool password)
{
    Ui::OldEdit edit;
    edit.text = Ui::TextField(FrontEnd::MaxCredentialBytes, password, Ui::TextField::Charset::Windows1252Xp);
    edit.base.width = EditWidth;
    edit.base.height = EditHeight;
    edit.textColor = EditTextColor;
    edit.backgroundColor = EditBackgroundColor;
    return edit;
}

void PlaceTheEdit(Ui::OldEdit& edit, const Ui::Rect& field, Core::PixelSize screen)
{
    edit.base.x = Render::Text::DesignX(field.x + EditInset, screen);
    edit.base.y = Render::Text::DesignY(field.y + EditInset, screen);
}
} // namespace

LoginLayout LayoutLogin(Core::PixelSize screen)
{
    const int x = (screen.width - Width) / 2;
    const int y = (screen.height - Height) * 2 / 3;
    return LoginLayout{
        .window = Ui::Rect{.x = x, .y = y, .width = Width, .height = Height},
        .account = Ui::Rect{.x = x + FieldLeft, .y = y + AccountTop, .width = FieldWidth, .height = FieldHeight},
        .password = Ui::Rect{.x = x + FieldLeft, .y = y + PasswordTop, .width = FieldWidth, .height = FieldHeight},
        .ok = Ui::Rect{.x = x + OkLeft, .y = y + ButtonsTop, .width = ButtonWidth, .height = ButtonHeight},
        .cancel = Ui::Rect{.x = x + CancelLeft, .y = y + ButtonsTop, .width = ButtonWidth, .height = ButtonHeight}};
}

LoginWindow::LoginWindow(Ui::TextureSizes sizes, const Tables::TextTable* texts)
    : m_sizes(std::move(sizes)), m_texts(texts), m_account(CredentialEdit(false)), m_password(CredentialEdit(true)),
      m_ok(OkSlot, ButtonWidth, ButtonHeight), m_cancel(CancelSlot, ButtonWidth, ButtonHeight)
{
}

void LoginWindow::Arm(std::string_view savedAccount)
{
    m_open = false;
    m_focus = LoginFocus::Account;
    m_account.text.SetText(savedAccount);
    m_password.text.SetText({});
    // 0x641696..0x6416bb: by the saved account's strlen.
    if (!savedAccount.empty())
    {
        FocusOn(LoginFocus::Password);
    }
}

void LoginWindow::Open()
{
    m_open = true;
    m_ok = Ui::Button(OkSlot, ButtonWidth, ButtonHeight);
    m_cancel = Ui::Button(CancelSlot, ButtonWidth, ButtonHeight);
}

void LoginWindow::FocusOn(LoginFocus focus)
{
    if (focus != m_focus)
    {
        Ui::SetTheEditComposition(Focused(), {}, 0, 0);
    }
    m_focus = focus;
    Focused().text.SelectAll();
}

void LoginWindow::Close()
{
    m_open = false;
}

bool LoginWindow::IsOpen() const
{
    return m_open;
}

LoginFocus LoginWindow::Focus() const
{
    return m_focus;
}

void LoginWindow::SetTitle(std::string title)
{
    m_title = std::move(title);
}

const Ui::TextField& LoginWindow::Account() const
{
    return m_account.text;
}

const Ui::TextField& LoginWindow::Password() const
{
    return m_password.text;
}

Ui::Rect LoginWindow::Bounds(Core::PixelSize screen) const
{
    return LayoutLogin(screen).window;
}

std::optional<LoginRequest> LoginWindow::Step(const Input::InputState& input, Core::PixelSize screen,
                                              Ui::NewUiTurn turn, Platform::IClipboard* clipboard)
{
    if (!m_open)
    {
        return std::nullopt;
    }
    Place(screen);
    const std::optional<Ui::Point> mouse = Ui::MouseOfTheTurn(turn, input, screen);
    if (turn.logic && mouse && input.WasPressed(Input::MouseButton::Left))
    {
        if (m_layout.account.Contains(*mouse))
        {
            FocusOn(LoginFocus::Account);
        }
        else if (m_layout.password.Contains(*mouse))
        {
            FocusOn(LoginFocus::Password);
        }
    }
    TypeInOrder(input.TextInputEvents(), turn, clipboard);

    const bool ok = m_ok.Step(input, mouse, turn.buttonClicked);
    const bool cancel = m_cancel.Step(input, mouse, turn.buttonClicked);
    if (!turn.logic)
    {
        return std::nullopt;
    }
    if (ok)
    {
        return Send();
    }
    if (cancel)
    {
        return Cancel();
    }
    // 0x6418b0: Enter and Esc, if the mouse's byte +0x31 (0x640850) is 0. Only its init writes it, at 0
    // (0x640926): they also work with a mouse button down.
    if (input.TakePress(Input::Key::Enter))
    {
        return Send();
    }
    if (input.TakePress(Input::Key::Escape))
    {
        return Cancel();
    }
    return std::nullopt;
}

void LoginWindow::Draw(const Ui::OldWindowDrawContext& context, Core::PixelSize screen)
{
    if (!m_open)
    {
        return;
    }
    Place(screen);
    // Spike (claude/spike-rmlui): the RmlUi account window (login.rml) draws instead.
    if (Ui::SpikeShows("login"))
    {
        Ui::SpikeSeenNow().account = true;
        return;
    }
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(Ui::PixelImage(BackgroundSlot, m_layout.window, m_sizes(BackgroundSlot)));
    sprites.Image(Ui::PixelImage(FieldSlot, m_layout.account, m_sizes(FieldSlot)));
    sprites.Image(Ui::PixelImage(FieldSlot, m_layout.password, m_sizes(FieldSlot)));
    sprites.Image(m_ok.Image(m_sizes));
    sprites.Image(m_cancel.Image(m_sizes));

    Ui::OldDraw::DrawTheOldEdit(context, m_account, m_focus == LoginFocus::Account);
    Ui::OldDraw::DrawTheOldEdit(context, m_password, m_focus == LoginFocus::Password);

    context.textColors = LabelStyle.colors;
    context.dcFont = LabelStyle.font;
    Render::Frame::ITextDrawer& text = context.text;
    const Ui::Rect& window = m_layout.window;
    const int labelX = Render::Text::DesignX(window.x + LabelLeft, screen);
    if (const auto accountLabel = Ui::TextAt(m_texts, AccountLabelText); accountLabel && !accountLabel->empty())
    {
        text.Draw(labelX, Render::Text::DesignY(window.y + AccountLabelTop, screen), *accountLabel, LabelStyle);
    }
    if (const auto passwordLabel = Ui::TextAt(m_texts, PasswordLabelText); passwordLabel && !passwordLabel->empty())
    {
        text.Draw(labelX, Render::Text::DesignY(window.y + PasswordLabelTop, screen), *passwordLabel, LabelStyle);
    }
    if (!m_title.empty())
    {
        text.Draw(Render::Text::DesignX(window.x + TitleLeft, screen),
                  Render::Text::DesignY(window.y + TitleTop, screen), m_title, LabelStyle);
    }
}

Ui::OldEdit& LoginWindow::Focused()
{
    return m_focus == LoginFocus::Account ? m_account : m_password;
}

void LoginWindow::TypeInOrder(std::span<const Input::TextInputEvent> events, const Ui::NewUiTurn& turn,
                              Platform::IClipboard* clipboard)
{
    for (const Input::TextInputEvent& event : events)
    {
        Ui::OldEdit& edit = Focused();
        if (event.kind == Input::TextInputEvent::Kind::Text)
        {
            Ui::SetTheEditComposition(edit, {}, 0, 0);
            Ui::TypeInTheEdit(edit, event.text);
            continue;
        }
        if (event.kind == Input::TextInputEvent::Kind::Composition)
        {
            Ui::SetTheEditComposition(edit, event.text, event.compositionStart, event.compositionLength);
            continue;
        }
        const std::optional<Ui::OldEditKey> key = Ui::EditKeyOf(event.key);
        if (!key)
        {
            continue;
        }
        // 0x4b4f12..0x4b4f80: Tab passes the focus to the next of the two (0x77f3b70) with sound 0x19.
        if (*key == Ui::OldEditKey::Tab && edit.compositionText.empty())
        {
            FocusOn(m_focus == LoginFocus::Account ? LoginFocus::Password : LoginFocus::Account);
            if (turn.buttonClicked)
            {
                turn.buttonClicked();
            }
            continue;
        }
        Ui::ApplyKeyToTheEdit(edit, *key, event.shift, event.ctrl, clipboard);
    }
}

void LoginWindow::Place(Core::PixelSize screen)
{
    m_layout = LayoutLogin(screen);
    m_ok.MoveTo(Ui::Point{m_layout.ok.x, m_layout.ok.y});
    m_cancel.MoveTo(Ui::Point{m_layout.cancel.x, m_layout.cancel.y});
    PlaceTheEdit(m_account, m_layout.account, screen);
    PlaceTheEdit(m_password, m_layout.password, screen);
}

LoginRequest LoginWindow::Send()
{
    // 0x641bf0: closes the top window and checks the fields, without touching them.
    m_open = false;
    if (m_account.text.Size() == 0)
    {
        return LoginRequest{.kind = LoginRequest::Kind::EmptyAccount, .credentials = {}};
    }
    if (m_password.text.Size() == 0)
    {
        return LoginRequest{.kind = LoginRequest::Kind::EmptyPassword, .credentials = {}};
    }
    LoginRequest request{.kind = LoginRequest::Kind::Submit,
                         .credentials = FrontEnd::Credentials{std::string(m_account.text.Value()),
                                                              std::string(m_password.text.Value())}};
    // The request holds the password now: the field does not keep a second copy for a crash report to find.
    m_password.text.Clear();
    return request;
}

LoginRequest LoginWindow::Cancel()
{
    m_open = false;
    return LoginRequest{.kind = LoginRequest::Kind::Cancel, .credentials = {}};
}
} // namespace Client::FrontEnd
