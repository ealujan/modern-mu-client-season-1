#include "FrontEnd/LoginWindow.h"

#include "FrontEnd/Credentials.h"
#include "Core/PixelSize.h"
#include "Tables/TextTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/Widget.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::FrontEnd
{
namespace
{
// 0x6415c0: the background (login_back, slot 0x13), the fields (login_me, 0x14) and the buttons of 0x61ccb0
// (message_ok_b_all, 0x724, and loding_cancel_b_all, 0x725), of three frames.
constexpr Render::TextureSlot BackgroundSlot{0x13};
constexpr Render::TextureSlot FieldSlot{0x14};
constexpr Render::TextureSlot OkSlot{0x724};
constexpr Render::TextureSlot CancelSlot{0x725};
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

// 0x641990: each field's content at (+6, +6); labels 450 and 451 at (+30, +113) and (+30, +139); the
// title at (+111, +80).
constexpr int FieldTextInset = 6;
constexpr std::size_t AccountLabelText = 450;
constexpr std::size_t PasswordLabelText = 451;
constexpr int LabelLeft = 30;
constexpr int AccountLabelTop = 113;
constexpr int PasswordLabelTop = 139;
constexpr int TitleLeft = 111;
constexpr int TitleTop = 80;

// 0x641a7a..0x641a91: the labels with DAT_05763560, in white and without a background. FieldStyle keeps
// MuRet's previous presentation: its effective colors and font still have to be checked against the
// configuration of the active EDIT, 0x468320 (06 § La cuenta y la clave).
constexpr Render::Text::TextStyle LabelStyle{Render::Text::FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
constexpr Render::Text::TextStyle FieldStyle{Render::Text::FontKind::Normal,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffd2e6ff}}};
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
    : m_sizes(std::move(sizes)), m_texts(texts), m_account(FrontEnd::MaxCredentialBytes, false),
      m_password(FrontEnd::MaxCredentialBytes, true), m_ok(OkSlot, ButtonWidth, ButtonHeight),
      m_cancel(CancelSlot, ButtonWidth, ButtonHeight)
{
}

void LoginWindow::Open(LoginFocus focus)
{
    m_open = true;
    m_focus = focus;
    m_ok = Ui::Button(OkSlot, ButtonWidth, ButtonHeight);
    m_cancel = Ui::Button(CancelSlot, ButtonWidth, ButtonHeight);
}

void LoginWindow::Close()
{
    m_open = false;
    m_password.Clear();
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
    return m_account;
}

const Ui::TextField& LoginWindow::Password() const
{
    return m_password;
}

Ui::Rect LoginWindow::Bounds(Core::PixelSize screen) const
{
    return LayoutLogin(screen).window;
}

std::optional<LoginRequest> LoginWindow::Step(const Input::InputState& input, Core::PixelSize screen,
                                              Ui::NewUiTurn turn)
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
            m_focus = LoginFocus::Account;
        }
        else if (m_layout.password.Contains(*mouse))
        {
            m_focus = LoginFocus::Password;
        }
    }
    TypeInOrder(input.Text());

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

void LoginWindow::Draw(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Core::PixelSize screen)
{
    if (!m_open)
    {
        return;
    }
    Place(screen);
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(Ui::PixelImage(BackgroundSlot, m_layout.window, m_sizes(BackgroundSlot)));
    sprites.Image(Ui::PixelImage(FieldSlot, m_layout.account, m_sizes(FieldSlot)));
    sprites.Image(Ui::PixelImage(FieldSlot, m_layout.password, m_sizes(FieldSlot)));
    sprites.Image(m_ok.Image(m_sizes));
    sprites.Image(m_cancel.Image(m_sizes));

    DrawField(text, m_account, m_layout.account, screen);
    DrawField(text, m_password, m_layout.password, screen);

    const Ui::Rect& window = m_layout.window;
    const int labelX = Render::Text::DesignX(window.x + LabelLeft, screen);
    if (const auto account = Ui::TextAt(m_texts, AccountLabelText); account && !account->empty())
    {
        text.Draw(labelX, Render::Text::DesignY(window.y + AccountLabelTop, screen), *account, LabelStyle);
    }
    if (const auto password = Ui::TextAt(m_texts, PasswordLabelText); password && !password->empty())
    {
        text.Draw(labelX, Render::Text::DesignY(window.y + PasswordLabelTop, screen), *password, LabelStyle);
    }
    if (!m_title.empty())
    {
        text.Draw(Render::Text::DesignX(window.x + TitleLeft, screen),
                  Render::Text::DesignY(window.y + TitleTop, screen), m_title, LabelStyle);
    }
}

Ui::TextField& LoginWindow::Focused()
{
    return m_focus == LoginFocus::Account ? m_account : m_password;
}

void LoginWindow::TypeInOrder(std::string_view typed)
{
    for (const char byte : typed)
    {
        if (byte == Input::TabChar)
        {
            m_focus = m_focus == LoginFocus::Account ? LoginFocus::Password : LoginFocus::Account;
        }
        else if (byte == Input::BackspaceChar)
        {
            Focused().Backspace();
        }
        else
        {
            Focused().Type(std::string_view(&byte, 1));
        }
    }
}

void LoginWindow::Place(Core::PixelSize screen)
{
    m_layout = LayoutLogin(screen);
    m_ok.MoveTo(Ui::Point{m_layout.ok.x, m_layout.ok.y});
    m_cancel.MoveTo(Ui::Point{m_layout.cancel.x, m_layout.cancel.y});
}

LoginRequest LoginWindow::Send()
{
    // 0x641bf0: closes the top window and checks the fields, without touching them: with the account empty,
    // the password stays for when the notice opens the account again.
    m_open = false;
    if (m_account.Size() == 0)
    {
        return LoginRequest{.kind = LoginRequest::Kind::EmptyAccount, .credentials = {}};
    }
    if (m_password.Size() == 0)
    {
        return LoginRequest{.kind = LoginRequest::Kind::EmptyPassword, .credentials = {}};
    }
    LoginRequest request{.kind = LoginRequest::Kind::Submit,
                         .credentials =
                             FrontEnd::Credentials{std::string(m_account.Value()), std::string(m_password.Value())}};
    m_password.Clear();
    return request;
}

LoginRequest LoginWindow::Cancel()
{
    // Close empties the password.
    Close();
    return LoginRequest{.kind = LoginRequest::Kind::Cancel, .credentials = {}};
}

void LoginWindow::DrawField(Render::Frame::ITextDrawer& text, const Ui::TextField& field, const Ui::Rect& area,
                            Core::PixelSize screen) const
{
    const int x = Render::Text::DesignX(area.x + FieldTextInset, screen);
    const int y = Render::Text::DesignY(area.y + FieldTextInset, screen);
    const std::string shown = field.Shown();
    if (!shown.empty())
    {
        text.Draw(x, y, shown, FieldStyle);
    }
}
} // namespace Client::FrontEnd
