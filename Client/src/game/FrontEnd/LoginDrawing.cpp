#include "FrontEnd/LoginDrawing.h"

#include "Core/PixelSize.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/ServerListWindow.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>

namespace Client::FrontEnd
{
namespace
{
bool IsPressed(Ui::ButtonState state)
{
    return state == Ui::ButtonState::Pressed || state == Ui::ButtonState::CheckedPressed;
}

// 0x6415c0: the background (login_back, slot 0x13), the fields (login_me, 0x14) and the buttons of 0x61ccb0
// (message_ok_b_all, 0x724, and loding_cancel_b_all, 0x725), of three frames.
constexpr Render::TextureSlot BackgroundSlot = Assets::TextureSlots::LoginBack;
constexpr Render::TextureSlot OkSlot = Assets::TextureSlots::OkButton;
constexpr Render::TextureSlot CancelSlot = Assets::TextureSlots::CancelButton;
// 0x641990: labels 450 and 451 at (+30, +113) and (+30, +139); the title at (+111, +80).
constexpr int LabelLeft = 30;
constexpr int AccountLabelTop = 113;
constexpr int PasswordLabelTop = 139;
constexpr int TitleLeft = 111;
constexpr int LoginTitleTop = 80;
// 0x641a7a..0x641a9b: the labels with DAT_05763560, in white and without a background.
constexpr Render::Text::TextStyle LabelStyle{Render::Text::FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};

void DrawTheLabel(Render::Frame::ITextDrawer& text, int x, int y, const std::string& label)
{
    if (!label.empty())
    {
        text.Draw(x, y, Ui::GameBytesOf(label), LabelStyle);
    }
}
} // namespace

void DrawLoginWindow(const LoginView& view, const Ui::OldEdit& account, const Ui::OldEdit& password,
                     const Ui::OldWindowDrawContext& context, const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    const LoginLayout layout = LayoutLoginAt(view.left, view.top);
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(Ui::PixelImage(BackgroundSlot, layout.window, sizes(BackgroundSlot)));
    sprites.Image(Ui::PixelImage(FieldSlot, layout.account, sizes(FieldSlot)));
    sprites.Image(Ui::PixelImage(FieldSlot, layout.password, sizes(FieldSlot)));
    sprites.Image(Ui::ButtonImageOf(OkSlot, layout.ok, view.ok.frame, sizes));
    sprites.Image(Ui::ButtonImageOf(CancelSlot, layout.cancel, view.cancel.frame, sizes));

    Ui::OldDraw::DrawTheShownEdit(context, account, view.account, view.focus == LoginFocus::Account);
    Ui::OldDraw::DrawTheShownEdit(context, password, view.password, view.focus == LoginFocus::Password);

    Render::Frame::ITextDrawer& text = context.text;
    const int labelX = Render::Text::DesignX(view.left + LabelLeft, screen);
    DrawTheLabel(text, labelX, Render::Text::DesignY(view.top + AccountLabelTop, screen), view.accountLabel);
    DrawTheLabel(text, labelX, Render::Text::DesignY(view.top + PasswordLabelTop, screen), view.passwordLabel);
    DrawTheLabel(text, Render::Text::DesignX(view.left + TitleLeft, screen),
                 Render::Text::DesignY(view.top + LoginTitleTop, screen), view.title);
}

namespace
{
// 0x6463b0: the lines go at (+11, +12) from the box, each 20 lower, with the font DAT_05763560, in white and with no
// background; the group 20 texts, at (90, 104), (90, 119) and (90, 134) of 640 × 480.
constexpr int DescriptionLeft = 11;
constexpr int DescriptionTop = 12;
constexpr int DescriptionLineStep = 20;
constexpr Render::Text::FontKind ListFont = Render::Text::FontKind::OtherFace12;
constexpr Render::PackedColor DescriptionColor{0xffffffff};
constexpr int GroupTwentyLeft = 90;
constexpr int GroupTwentyTop = 104;
constexpr int GroupTwentyStep = 15;

Render::UiImage ImageOfThePiece(const ServerFramePiece& piece, const Ui::TextureSizes& sizes)
{
    Render::UiImage image = Ui::PixelImage(
        ServerFrameSlot, Ui::Rect{.x = piece.left, .y = piece.top, .width = piece.width, .height = piece.height},
        sizes(ServerFrameSlot));
    if (piece.u != 0 || piece.v != 0)
    {
        image.frameLeft = piece.u;
        image.frameTop = piece.v;
    }
    return image;
}

// 2: for each line, the pieces of the column with the same number and the line.
void DrawTheDescription(const ServerListView& view, const Ui::Rect& box, Render::SpriteBatch& sprites,
                        Render::Frame::ITextDrawer& text, const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    for (std::size_t line = 0; line < DescriptionLines; ++line)
    {
        for (const ServerFramePiece& piece : view.frame)
        {
            if (static_cast<std::size_t>(piece.line) == line)
            {
                sprites.Image(ImageOfThePiece(piece, sizes));
            }
        }
        // 0x5542f0 does not draw an empty text.
        if (line < view.description.size() && !view.description[line].empty())
        {
            const int y = box.y + DescriptionTop + static_cast<int>(line) * DescriptionLineStep;
            text.Draw(Render::Text::DesignX(box.x + DescriptionLeft, screen), Render::Text::DesignY(y, screen),
                      Ui::GameBytesOf(view.description[line]),
                      Render::Text::TextStyle{ListFont, Render::Text::TextColors{.text = DescriptionColor}});
        }
    }
}

// 3: the buttons with their labels (0x66a090), first the group ones, then the servers', then the bars.
void DrawTheButtons(const ServerListView& view, const ServerListLayout& layout, Render::SpriteBatch& sprites,
                    Render::Frame::ITextDrawer& text, const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    for (std::size_t i = 0; i < view.groups.size(); ++i)
    {
        const Ui::ButtonView& group = view.groups[i];
        sprites.Image(Ui::ButtonImageOf(ServerGroupButtonSlot, layout.groupButtons[i], group.frame, sizes));
        static_cast<void>(Ui::DrawTheButtonLabel(text, screen, layout.groupButtons[i], Ui::GameBytesOf(group.label),
                                                 IsPressed(group.state), ServerGroupColors.Of(group.state)));
    }
    for (std::size_t i = 0; i < view.servers.size(); ++i)
    {
        const ServerButtonView& server = view.servers[i];
        const Ui::ButtonColors& colors = server.nonPvp ? ServerNonPvpColors : ServerColors;
        sprites.Image(Ui::ButtonImageOf(ServerButtonSlot, layout.serverButtons[i], server.button.frame, sizes));
        static_cast<void>(Ui::DrawTheButtonLabel(text, screen, layout.serverButtons[i],
                                                 Ui::GameBytesOf(server.button.label), IsPressed(server.button.state),
                                                 colors.Of(server.button.state)));
    }
    for (std::size_t i = 0; i < view.servers.size(); ++i)
    {
        Render::UiImage bar = Ui::PixelImage(ServerLoadBarSlot, layout.loadBars[i], sizes(ServerLoadBarSlot));
        // 0x640580 changes its width with 0x647370(width, 0, 1): the right u, without the half texel.
        bar.width = view.servers[i].loadWidth;
        bar.resizedWidth = true;
        sprites.Image(bar);
    }
}
} // namespace

void DrawServerList(const ServerListView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                    const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    const ServerListLayout layout = LayoutServerList(screen, view.descriptionHeight, view.servers.size());
    sprites.SetBlend(Render::BlendMode::Alpha);
    // 1: the box, open with a group chosen (0x645ba0).
    if (view.descriptionShown)
    {
        for (const Render::UiImage& image : DescriptionBoxImages(layout.description, sizes))
        {
            sprites.Image(image);
        }
    }
    static_assert(DescriptionLines == std::tuple_size<decltype(ServerListFrame::corners)>::value,
                  "un renglón por columna");
    DrawTheDescription(view, layout.description, sprites, text, sizes, screen);
    DrawTheButtons(view, layout, sprites, text, sizes, screen);
    // 4: with group 20, its three texts, in the last label's color (Q-C83).
    for (std::size_t k = 0; k < view.groupTwenty.size(); ++k)
    {
        if (!view.groupTwenty[k].empty())
        {
            text.Draw(GroupTwentyLeft, GroupTwentyTop + static_cast<int>(k) * GroupTwentyStep,
                      Ui::GameBytesOf(view.groupTwenty[k]),
                      Render::Text::TextStyle{ListFont, Render::Text::TextColors{.text = view.groupTwentyColor}});
        }
    }
}
} // namespace Client::FrontEnd

namespace Client::FrontEnd
{
namespace
{
// 0x63f020 and 0x63fc50: the two halves of the illustration (0x6f8 and 0x6f9, 400 × 400 at (0, 126) and
// (400, 126)), the ornament (deco.tga, 189 × 103, unscaled), the logo (cr_mu_lo.tga, 290 × 41, at (241, 549)), the
// untextured bars (800 × 42 at (0, 42 · i)) and the button of message_close_b_all, 54 × 30 with three frames.
constexpr Render::TextureSlot FirstIllustrationSlot = Assets::TextureSlots::CreditIllustrations;
constexpr Render::TextureSlot DecoSlot = Assets::TextureSlots::LoginDeco;
constexpr Render::TextureSlot LogoSlot{0x1a};
constexpr int IllustrationSize = 400;
constexpr int IllustrationTop = 0x7e;
constexpr int DecoWidth = 0xbd;
constexpr int DecoHeight = 0x67;
constexpr int LogoLeft = 0xf1;
constexpr int LogoTop = 0x225;
constexpr int LogoWidth = 0x122;
constexpr int LogoHeight = 0x29;
constexpr int BarWidth = 0x320;
constexpr int BarHeight = 0x2a;
constexpr int CloseWidth = 0x36;
constexpr int CloseHeight = 0x1e;
constexpr int CloseLeft = 0x7a;
constexpr int CloseTop = 0x3f;

// 0x63f6b0: the title and the role in 0xffe2e2e2, at 20 and 46, centered in the width; the names in
// 0xffc1eeff, at 72, in columns (0x5542f0 with mode 2).
constexpr int TitleTop = 0x14;
constexpr int RoleTop = 0x2e;
constexpr int NamesTop = 0x48;
constexpr Render::Text::TextStyle TitleStyle{Render::Text::FontKind::Credits,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffe2e2e2}}};
constexpr Render::Text::TextStyle NameStyle{Render::Text::FontKind::Credits,
                                            Render::Text::TextColors{.text = Render::PackedColor{0xffc1eeff}}};

float AlphaOf(std::uint8_t alpha)
{
    return static_cast<float>(alpha) / 255.0f;
}

// 0x5542f0 with mode 2: `line` centered in `width` pixels from the 640 × 480 x `designX`, like a
// button's label (Button::DrawLabel). It does not draw an empty text.
void DrawCentered(Render::Frame::ITextDrawer& text, int designX, int designY, int width, const std::string& utf8,
                  const Render::Text::TextStyle& style, Core::PixelSize screen)
{
    if (utf8.empty())
    {
        return;
    }
    const std::string line = Ui::GameBytesOf(utf8);
    const Render::Text::TextExtent extent = text.Measure(style.font, line);
    const auto left = static_cast<int>(Render::ScaleX(static_cast<float>(designX), screen));
    text.Draw(Render::Text::DesignX(left + (width - extent.width) / 2, screen), designY, line, style);
}

void DrawTheIllustration(const CreditsView& view, Render::SpriteBatch& sprites, const Ui::TextureSizes& sizes)
{
    // 0x63f6c8: +0x40, +0xe8, +0x190 and +0x238 (0x647650).
    for (std::uint16_t half = 0; half < 2; ++half)
    {
        const Render::TextureSlot slot{static_cast<std::uint16_t>(FirstIllustrationSlot.value + half)};
        Render::UiImage image = Ui::PixelImage(slot,
                                               Ui::Rect{.x = IllustrationSize * half,
                                                        .y = IllustrationTop,
                                                        .width = IllustrationSize,
                                                        .height = IllustrationSize},
                                               sizes(slot));
        image.scaleX = view.scaleX;
        image.scaleY = view.scaleY;
        image.color.alpha = AlphaOf(view.illustrationAlpha);
        sprites.Image(image);
    }
}

void DrawTheCreditsTexts(const CreditsView& view, Render::Frame::ITextDrawer& text, Core::PixelSize screen)
{
    DrawCentered(text, 0, TitleTop, screen.width, view.title, TitleStyle, screen);
    DrawCentered(text, 0, RoleTop, screen.width, view.role, TitleStyle, screen);
    for (const CreditsName& name : view.names)
    {
        DrawCentered(text, name.left, NamesTop, name.width, name.text, NameStyle, screen);
    }
}
} // namespace

void DrawCredits(const CreditsView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                 const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    // 0x66a050: the base of 0x669c70 with alpha at 0xff (0x63f13b).
    Ui::DarkenTheWholeScreen(sprites, 1.0f);
    sprites.SetColor(Render::Color{});
    DrawTheIllustration(view, sprites, sizes);
    sprites.Image(Ui::PixelImage(
        DecoSlot, Ui::Rect{.x = view.decoLeft, .y = view.decoTop, .width = DecoWidth, .height = DecoHeight},
        sizes(DecoSlot)));
    Render::UiImage logo = Ui::PixelImage(
        LogoSlot, Ui::Rect{.x = LogoLeft, .y = LogoTop, .width = LogoWidth, .height = LogoHeight}, sizes(LogoSlot));
    logo.scaleX = view.scaleX;
    logo.scaleY = view.scaleY;
    sprites.Image(logo);
    DrawTheCreditsTexts(view, text, screen);
    // 0x63f953: the three bars, black (+0x61..+0x63 at 0), with their alpha.
    for (std::size_t row = 0; row < view.barAlphas.size(); ++row)
    {
        sprites.Image(Render::UiImage{
            .slot = std::nullopt,
            .x = 0,
            .y = BarHeight * static_cast<int>(row),
            .width = BarWidth,
            .height = BarHeight,
            .scaleX = view.scaleX,
            .scaleY = view.scaleY,
            .color = Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = AlphaOf(view.barAlphas[row])}});
    }
    sprites.SetColor(Render::Color{});
    // 0x66a090
    const Ui::Rect close{
        .x = view.decoLeft + CloseLeft, .y = view.decoTop + CloseTop, .width = CloseWidth, .height = CloseHeight};
    sprites.Image(Ui::ButtonImageOf(CloseSlot, close, view.close.frame, sizes));
}

namespace
{
// The texts rest on the bottom y, and the x where the 454 ends and the 455 starts (0x14f).
constexpr int TextSplit = 335;
} // namespace

void DrawLoginTexts(const LoginTextsView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    {
        const Render::CanvasScope center(sprites, Render::Canvas::Center);
        if (view.left.has_value())
        {
            text.Draw(view.leftX, view.textsTop, Ui::GameBytesOf(*view.left), LoginTextStyle);
        }
        if (view.right.has_value())
        {
            text.Draw(TextSplit, view.textsTop, Ui::GameBytesOf(*view.right), LoginTextStyle);
        }
    }
    if (view.version.has_value())
    {
        const Render::CanvasScope left(sprites, Render::Canvas::Left);
        text.Draw(0, view.versionTop, Ui::GameBytesOf(*view.version), LoginTextStyle);
    }
}
} // namespace Client::FrontEnd
