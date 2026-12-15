#include "Chat/ChatDrawing.h"

#include "Chat/ChatLogDraw.h"
#include "Chat/ChatViews.h"
#include "Core/Windows1252BestFit.h"
#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/ChatInput.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/EditView.h"
#include "Ui/HudPrimitives.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Chat
{
namespace
{
constexpr std::int32_t NameX = 10;
// 0x45c460: 40 high every side.
constexpr std::int32_t SideHeight = 0x28;
// 0x6b8864, 0x6b87f8 and 0x6b8820: the background 12 taller, the sides 5 wide and the last pair 22 higher.
constexpr float BackgroundExtra = 12.0f;
constexpr float SideWidth = 5.0f;
constexpr float LastSideRise = 22.0f;
// 0x6b8b10, 0x6b86c4 and 0x6b8a44: the arrows, 21 from the right edge, the upper one 8 below the top edge and the
// lower one, flipped, 4 above the bottom one.
constexpr float ArrowInset = 21.0f;
constexpr float ArrowTop = 8.0f;
constexpr float ArrowBottom = 4.0f;
constexpr float ArrowSize = 13.0f;
// 0x6b8878 and 0x6b8818: the thumb, 7 from the right edge minus its width and 2 narrower.
constexpr float TrackInset = 8.0f;
constexpr float ThumbInset = 7.0f;
constexpr float ThumbNarrower = 2.0f;
// 0x6b880c, 0x6b86c4 and 0x6b8a44: the grip, 28 from the right edge and at (y − h) − 8 + 4.
constexpr float GripInset = 28.0f;
constexpr float GripAbove = 8.0f;
constexpr float GripDown = 4.0f;
constexpr float GripWidth = 22.0f;
constexpr float GripHeight = 12.0f;
// 0x45c460's UVs: 0x3f550000, 0x3f200000, 0x3f500000, 0x3f300000 and 0x3f400000.
constexpr float FrameDu = 0.83203125f;
constexpr float FrameDv = 0.625f;
constexpr float SideUv = 0.625f;
constexpr float TrackUv = 0.8125f;
constexpr float ThumbUv = 0.6875f;
constexpr float GripDv = 0.75f;
// 0x3f19999a, 0x3dcccccd, 0x3e4ccccd, 0x3f333333 and 0x3f4ccccd.
constexpr float ArrowAlpha = 0.6f;
constexpr float HighlightAlpha = 0.1f;
constexpr float HoverAlpha = 0.2f;
constexpr float Pressed = 0.7f;
constexpr float Darker = 0.8f;
// 0x6b8850: 1/16.
constexpr float Sixteenth = 0.0625f;
// 0x45d420: the buttons, from (295, 417) every 18, of 16 × 16.
constexpr float ButtonsX = 295.0f;
constexpr float ButtonsY = 417.0f;
constexpr float ButtonsStep = 18.0f;
constexpr float ButtonSize = 16.0f;
// 0x3f700000: the F2 button turned off.
constexpr float OffButtonUv = 0.9375f;
// 0x6b87a8 and 0x6b8f00: the help, 10 higher and 16 more to the left.
constexpr float HelpRise = 10.0f;
constexpr float HelpLeft = 16.0f;

// 0x5aa9a0: the input's box (slots 0xf8 and 0xf9, dialogue1 and dialogue2), the F3 indicator (0xef, dialogue2_1) and
// the whisper names' column.
constexpr std::uint16_t ChatBoxLeftSlot = 0xf8;
constexpr std::uint16_t ChatBoxRightSlot = 0xf9;
constexpr std::uint16_t WhisperModeSlot = 0xef;
constexpr int WhisperNamesLeft = 0x178;

// _ftol (0x69fd3c): truncates toward 0.
std::int32_t Truncate(double value)
{
    return static_cast<std::int32_t>(value);
}

using Math::F32;

float F32(std::int32_t value)
{
    return static_cast<float>(value);
}

// The view's UTF-8 given back as the game's Windows-1252 bytes (the inverse of the fills' Core::DecodeWindows1252). A
// text that is not UTF-8, which no fill makes, is not drawn.
std::string BytesOf(const std::string& utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

// 0x621b60(slot, x, y, w, h, u, v, du, dv, 1, 1, 0): scaled, with whatever color is set.
void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u,
          float v, float du, float dv)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

void White(Render::SpriteBatch& sprites, float alpha)
{
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, alpha});
}

// 0x45d230(slot, pressed, x, y, w, h, alpha, flipped): a button of 16 pixels per frame. Released, the quad (flipped
// with the negative height); pressed with the button down, darker and moved by one point; pressed without the button,
// with a white veil of alpha 0.1 on top. It leaves the color at (1, 1, 1, alpha).
void Button(Render::SpriteBatch& sprites, std::uint16_t slot, std::string_view kind, float x, float y, float width,
            float height, float alpha, bool flipped)
{
    const bool pressed = kind != "normal";
    const bool leftDown = kind == "apretado";
    const float sign = flipped ? -1.0f : 1.0f;
    if (!pressed)
    {
        Quad(sprites, slot, x, y, width, F32(static_cast<double>(sign) * static_cast<double>(height)), 0.0f, 0.0f,
             F32(static_cast<double>(width) * static_cast<double>(Sixteenth)),
             F32(static_cast<double>(height) * static_cast<double>(Sixteenth)));
        return;
    }
    if (leftDown)
    {
        sprites.SetColor(Render::Color{Darker, Darker, Darker, alpha});
        const double inner = static_cast<double>(height) - 1.0;
        float drawn = height;
        float v = 0.0f;
        if (flipped)
        {
            drawn = F32(static_cast<double>(height) * -1.0);
            v = Sixteenth;
        }
        Quad(sprites, slot, F32(static_cast<double>(x) + 1.0), F32(static_cast<double>(y) + 1.0), width, drawn, 0.0f, v,
             F32((static_cast<double>(width) - 1.0) * static_cast<double>(Sixteenth)),
             F32(inner * static_cast<double>(Sixteenth)));
        White(sprites, alpha);
        return;
    }
    const float drawn = F32(static_cast<double>(sign) * static_cast<double>(height));
    Quad(sprites, slot, x, y, width, drawn, 0.0f, 0.0f,
         F32(static_cast<double>(width) * static_cast<double>(Sixteenth)),
         F32(static_cast<double>(height) * static_cast<double>(Sixteenth)));
    White(sprites, HighlightAlpha);
    sprites.ColorQuad(x, y, width, drawn);
    sprites.EnableTexture();
    White(sprites, alpha);
}

struct LogPass
{
    Render::SpriteBatch& sprites;
    const ChatLogView& view;
    float x = 0.0f;
    float width = 0.0f;
    // The frame's top edge.
    float top = 0.0f;
};

void DrawTheSides(const LogPass& pass)
{
    Render::SpriteBatch& sprites = pass.sprites;
    const ChatLogView& view = pass.view;
    const float x = pass.x;
    const float width = pass.width;
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{0.0f, 0.0f, 0.0f, view.backgroundAlpha});
    sprites.ColorQuad(x, pass.top, width, F32(static_cast<double>(view.height) + static_cast<double>(BackgroundExtra)));
    sprites.SetColor(Render::Color{});
    sprites.SetBlend(Render::BlendMode::Opaque);
    const std::int32_t top = view.frameY - view.height;
    Quad(sprites, ChatFrameSlot, x, F32(top), width, SideWidth, 0.0f, 0.0f, FrameDu, FrameDv);
    const float right = F32(static_cast<double>(x) + static_cast<double>(width) - static_cast<double>(SideWidth));
    std::int32_t sideY = top + 5;
    for (std::int32_t side = 0; side < view.sides; ++side)
    {
        Quad(sprites, ChatSideSlot, x, F32(sideY), SideWidth, F32(SideHeight), 0.0f, 0.0f, SideUv, SideUv);
        Quad(sprites, ChatSideSlot, right, F32(sideY), SideWidth, F32(SideHeight), 0.0f, 0.0f, SideUv, SideUv);
        sideY += SideHeight;
    }
    const float lastY = F32(static_cast<double>(sideY) - static_cast<double>(LastSideRise));
    Quad(sprites, ChatSideSlot, x, lastY, SideWidth, F32(SideHeight), 0.0f, 0.0f, SideUv, SideUv);
    Quad(sprites, ChatSideSlot, right, lastY, SideWidth, F32(SideHeight), 0.0f, 0.0f, SideUv, SideUv);
}

void DrawTheArrows(const LogPass& pass)
{
    Render::SpriteBatch& sprites = pass.sprites;
    const ChatLogView& view = pass.view;
    sprites.SetBlend(Render::BlendMode::Alpha);
    White(sprites, ArrowAlpha);
    const float arrowX =
        F32(static_cast<double>(pass.x) + static_cast<double>(pass.width) - static_cast<double>(ArrowInset));
    const float y = F32(view.frameY);
    Button(sprites, ChatArrowSlot, view.upArrow, arrowX,
           F32(static_cast<double>(y) - static_cast<double>(F32(view.height)) + static_cast<double>(ArrowTop)),
           ArrowSize, ArrowSize, ArrowAlpha, false);
    Button(sprites, ChatArrowSlot, view.downArrow, arrowX,
           F32(static_cast<double>(y) - static_cast<double>(ArrowBottom)), ArrowSize, ArrowSize, ArrowAlpha, true);
}

void DrawTheThumb(const LogPass& pass)
{
    Render::SpriteBatch& sprites = pass.sprites;
    const ChatLogView& view = pass.view;
    const bool hovered = view.thumb != "normal";
    const double right0 =
        static_cast<double>(pass.x) + static_cast<double>(pass.width) - static_cast<double>(view.thumbWidth);
    const float trackHeight = F32(static_cast<double>(view.barBottom) - static_cast<double>(view.barTop));
    Quad(sprites, ChatTrackSlot, F32(right0 - static_cast<double>(TrackInset)), view.barTop, view.thumbWidth,
         trackHeight, 0.0f, 0.0f, TrackUv, TrackUv);
    const float thumbX = F32(right0 - static_cast<double>(ThumbInset));
    const float thumbWidth = F32(static_cast<double>(view.thumbWidth) - static_cast<double>(ThumbNarrower));
    std::optional<std::array<float, 2>> veil;
    if (view.scrolls)
    {
        Quad(sprites, ChatThumbSlot, thumbX, view.barTop, thumbWidth, trackHeight, 0.0f, 0.0f, ThumbUv, ThumbUv);
        if (hovered)
        {
            const float shade = view.thumb == "apretado" ? 0.0f : 1.0f;
            sprites.SetColor(Render::Color{shade, shade, shade, HighlightAlpha});
            veil = std::array<float, 2>{view.barTop, trackHeight};
        }
    }
    else
    {
        Quad(sprites, ChatThumbSlot, thumbX, view.thumbY, thumbWidth, view.thumbHeight, 0.0f, 0.0f, ThumbUv, ThumbUv);
        if (hovered)
        {
            if (view.thumb == "arrastrado")
                sprites.SetColor(Render::Color{0.0f, 0.0f, 0.0f, HighlightAlpha});
            else
                sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, HoverAlpha});
            veil = std::array<float, 2>{view.thumbY, view.thumbHeight};
        }
    }
    if (veil)
    {
        sprites.ColorQuad(thumbX, (*veil)[0], thumbWidth, (*veil)[1]);
        sprites.EnableTexture();
        White(sprites, ArrowAlpha);
    }
    const float grip = view.gripPressed ? Pressed : 1.0f;
    sprites.SetColor(Render::Color{grip, grip, grip, 1.0f});
    Quad(sprites, ChatGripSlot,
         F32(static_cast<double>(pass.x) + static_cast<double>(pass.width) - static_cast<double>(GripInset)),
         F32(static_cast<double>(F32(view.frameY)) - static_cast<double>(F32(view.height)) -
             static_cast<double>(GripAbove) + static_cast<double>(GripDown)),
         GripWidth, GripHeight, 0.0f, 0.0f, ThumbUv, GripDv);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheFilterTitle(const ChatLogView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (view.filterTitle.empty())
        return;
    const Render::Text::TextColors colors{.text = Render::PackedColor{0xffc8dce6u},
                                          .background = Render::PackedColor{view.framed ? 0u : 0x96000000u}};
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    text.Draw(view.x + NameX, view.frameY, BytesOf(view.filterTitle),
              Render::Text::TextStyle{.font = Render::Text::FontKind::Bold, .colors = colors});
    sprites.SetBlend(Render::BlendMode::Opaque);
}

// 0x45c460, the vtable + 0x7c: the frame and the bar with the log in its window; the filter's title, always.
void DrawTheFrame(const ChatLogView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (view.framed)
    {
        const LogPass pass{.sprites = sprites,
                           .view = view,
                           .x = F32(view.x),
                           .width = F32(view.width),
                           .top = F32(static_cast<double>(view.frameY) - static_cast<double>(view.height))};
        DrawTheSides(pass);
        DrawTheArrows(pass);
        DrawTheThumb(pass);
    }
    DrawTheFilterTitle(view, sprites, text);
}

std::optional<std::int32_t> TypeOfKind(const std::string& kind)
{
    for (std::size_t type = 0; type < ChatTypeKinds.size(); ++type)
    {
        if (kind == ChatTypeKinds[type])
            return static_cast<std::int32_t>(type);
    }
    return std::nullopt;
}

// With the log in its window, a black background is not drawn.
void ClearBlackBackground(bool framed, Render::Text::TextColors& colors)
{
    if (framed && (Render::BitsOf(colors.background) & 0xffffffu) == 0)
        colors.background = Render::PackedColor{};
}

// A kind's colours: the type's, or the ones the row carries.
Render::Text::TextColors ColorsOfKind(const ChatLogView& view, const ChatLogRow& row, const std::string& kind,
                                      bool name)
{
    Render::Text::TextColors colors{};
    if (const std::optional<std::int32_t> type = TypeOfKind(kind))
    {
        colors = ChatTypeColors(*type, name).value_or(colors);
        ClearBlackBackground(view.framed, colors);
        if (name && row.blinking)
            std::swap(colors.text, colors.background);
        return colors;
    }
    colors = {.text = Render::PackedColor{row.inheritedText},
              .background = Render::PackedColor{row.inheritedBackground}};
    ClearBlackBackground(view.framed, colors);
    return colors;
}

// 0x45cbb0: the name at x + 10 and the text after it, on the row's top.
void DrawTheRow(const ChatLogView& view, const ChatLogRow& row, Render::SpriteBatch& sprites,
                Render::Frame::ITextDrawer& text)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    constexpr Render::Text::FontKind Font = Render::Text::FontKind::Normal;
    if (!row.name.empty())
        text.Draw(view.x + NameX, row.top, BytesOf(row.name),
                  Render::Text::TextStyle{.font = Font, .colors = ColorsOfKind(view, row, row.nameKind, true)});
    if (!row.text.empty())
        text.Draw(view.x + NameX + row.nameWidth, row.top, BytesOf(row.text),
                  Render::Text::TextStyle{.font = Font, .colors = ColorsOfKind(view, row, row.textKind, false)});
    sprites.SetBlend(Render::BlendMode::Opaque);
}

// 0x45d420: the F2 button (turned off, darker and moved by one point), the size one and the transparency one, and the
// help of the one under the mouse.
void DrawTheButtons(const ChatLogView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.buttonsShown)
        return;
    const float alpha = view.buttonsAlpha;
    sprites.SetBlend(Render::BlendMode::Alpha);
    White(sprites, alpha);
    const float second = F32(static_cast<double>(ButtonsStep) + static_cast<double>(ButtonsX));
    const float third =
        F32(static_cast<double>(ButtonsStep) + static_cast<double>(ButtonsStep) + static_cast<double>(ButtonsX));
    if (view.buttons[0] == "apagado")
    {
        sprites.SetColor(Render::Color{Pressed, Pressed, Pressed, alpha});
        Quad(sprites, ChatShowButtonSlot, ButtonsX + 1.0f, ButtonsY + 1.0f, ButtonSize, ButtonSize, 0.0f, 0.0f,
             OffButtonUv, OffButtonUv);
        White(sprites, alpha);
    }
    else
        Button(sprites, ChatShowButtonSlot, view.buttons[0], ButtonsX, ButtonsY, ButtonSize, ButtonSize, alpha, false);
    Button(sprites, ChatSizeButtonSlot, view.buttons[1], second, ButtonsY, ButtonSize, ButtonSize, alpha, false);
    Button(sprites, ChatAlphaButtonSlot, view.buttons[2], third, ButtonsY, ButtonSize, ButtonSize, alpha, false);
    if (view.help)
    {
        const std::array<float, 3> xs{ButtonsX, second, third};
        Ui::DrawHelp(sprites, text, Truncate(static_cast<double>(xs[*view.help]) - static_cast<double>(HelpLeft)),
                     Truncate(static_cast<double>(ButtonsY) - static_cast<double>(HelpRise)), BytesOf(view.helpText));
    }
    sprites.SetColor(Render::Color{});
    sprites.SetBlend(Render::BlendMode::Opaque);
}

// 0x468320 of one EDIT: what the view shows, in the EDIT's own ink.
void DrawTheEdit(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const Ui::OldEdit& edit,
                 const Ui::EditView& shown, bool focused)
{
    if (edit.base.state == Ui::HiddenWindow)
        return;
    Render::Text::FontKind font = shown.dcFont;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext context{.sprites = sprites, .text = text, .dcFont = font, .textColors = colors};
    Ui::OldDraw::DrawTheShownEdit(context, edit, shown, focused);
}
} // namespace

std::optional<Render::Text::TextColors> ChatTypeColors(std::int32_t type, bool name)
{
    using Render::PackedColor;
    switch (type)
    {
    case 0:
        return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0x9632c8ffu}};
    case 1:
        return Render::Text::TextColors{.text = PackedColor{0xffff9664u}, .background = PackedColor{0x96000000u}};
    case 2:
        return Render::Text::TextColors{.text = PackedColor{0xff001effu}, .background = PackedColor{0x96000000u}};
    case 3:
        return Render::Text::TextColors{.text = PackedColor{name ? 0xffefdccdu : 0xffc8dce6u},
                                        .background = PackedColor{0x96000000u}};
    case 4:
        return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0x96ffc800u}};
    case 5:
        return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0xc896ff00u}};
    case 6:
        // The text of the 6 has no case: it keeps what it finds.
        if (name)
            return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0xc800c8c8u}};
        return std::nullopt;
    default:
        return std::nullopt;
    }
}

void DrawTheChatLogView(const ChatLogView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    DrawTheFrame(view, sprites, text);
    sprites.SetColor(Render::Color{});
    for (const ChatLogRow& row : view.rows)
        DrawTheRow(view, row, sprites, text);
    DrawTheButtons(view, sprites, text);
}

void DrawTheChatInputView(const ChatInputView& view, const Ui::ChatInputState& input, Render::SpriteBatch& sprites,
                          Render::Frame::ITextDrawer& text)
{
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    if (!view.boxShown)
        return;
    sprites.SetBlend(Render::BlendMode::Opaque);
    Quad(sprites, ChatBoxLeftSlot, 186.0f, 415.0f, 134.0f, 29.0f, 0.0f, 0.0f, 0.51953125f, 0.90625f);
    Quad(sprites, ChatBoxRightSlot, 320.0f, 415.0f, 134.0f, 29.0f, 0.0f, 0.0f, 0.51953125f, 0.90625f);
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (view.fieldsShown)
    {
        DrawTheEdit(sprites, text, input.message, view.message, input.focus == Ui::ChatFocus::Message);
        DrawTheEdit(sprites, text, input.whisper, view.whisper, input.focus == Ui::ChatFocus::Whisper);
    }
    for (const auto& [top, name] : view.whisperNames)
    {
        if (!name.empty())
            text.Draw(WhisperNamesLeft, top, BytesOf(name),
                      Render::Text::TextStyle{.font = Render::Text::FontKind::Normal, .colors = WhisperNamesColors});
    }
    if (view.whisperMode)
        Quad(sprites, WhisperModeSlot, 432.0f, 420.0f, 15.0f, 16.0f, 0.0f, 0.0f, 0.9375f, 1.0f);
}
} // namespace Client::Chat
