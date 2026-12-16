#include "Ui/OldWindowViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/LetterWindowViewDrawing.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/FriendWindowViewDrawing.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindowViews.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>

namespace Client::Ui
{
namespace
{
using OldDraw::Gray;
using OldDraw::Quad;
using OldDraw::SetThePalette;
using OldDraw::ToFloat;
using OldDraw::WhiteWithTexture;

constexpr std::int32_t ShadowIndex = 3;
// 0x492500: the shadow falls 5 lower; with the border, 10 shorter.
constexpr float ShadowDrop = 5.0f;
constexpr float ShadowCut = 10.0f;
// The title bar, 15 high at (x + 6, y + 5) and 12 narrower, with 1 x 0.9375 of the texture.
constexpr float TitleBarX = 6.0f;
constexpr float TitleBarY = 5.0f;
constexpr float TitleBarCut = 12.0f;
constexpr float TitleBarHeight = 15.0f;
constexpr float TitleBarDv = 0.9375f;
// The bar's edges: points at y + 5 and y + 19 and a 13 line at y + 6, at x + 5 and at x + w - 6.
constexpr float TitleEdgeLeft = 5.0f;
constexpr float TitleEdgeRight = 6.0f;
constexpr float TitleEdgeTop = 5.0f;
constexpr float TitleEdgeMiddle = 6.0f;
constexpr float TitleEdgeLength = 13.0f;
constexpr float TitleEdgeBottom = 19.0f;
// The line under the title, at (x + 5, y + 20), 10 narrower.
constexpr float TitleLineX = 5.0f;
constexpr float TitleLineY = 20.0f;
constexpr float TitleLineCut = 10.0f;
// The bar's buttons: 9 x 9 at y + 8, with 0.28125 of the texture per side. Minimize is at x + w - 0x1b or, with
// stretch, at x + w - 0x26; stretch at x + w - 27, and the cross at x + w - 16.
constexpr float TitleButtonSize = 9.0f;
constexpr float TitleButtonY = 8.0f;
constexpr float MinimizeAloneX = 27.0f;
constexpr float MinimizeWithStretchX = 38.0f;
constexpr float StretchButtonX = 27.0f;
constexpr float CloseButtonX = 16.0f;
constexpr float TitleButtonUv = 0.28125f;
// The resize grip, 9 x 9 at (x + w - 10, y + h - 10), with 0.5625 of the texture.
constexpr float ResizeGripInset = 10.0f;
constexpr float ResizeGripSize = 9.0f;
constexpr float ResizeGripUv = 0.5625f;
// The glColor4f grays: for windows not on top (0.5), for a button without the mouse (0.8) and pressed (0.6).
constexpr float DimGray = 0.5f;
constexpr float IdleGray = 0.8f;
constexpr float PressedGray = 0.6f;

// 0x492180(x, y, w, h): the three-edge border (palette 0, 1 and 2) on top, bottom, left and right, and the four
// corners in 4; not the bottom right one with the resize grip.
void DrawTheEdges(Render::SpriteBatch& sprites, const OldFrameView& frame)
{
    const float x = ToFloat(frame.left);
    const float y = ToFloat(frame.top);
    const float w = ToFloat(frame.width);
    const float h = ToFloat(frame.height);
    const float bottom = y + h;
    const float right = x + w;
    SetThePalette(sprites, 0, 1.0f);
    sprites.ColorQuad(x, y, w, 1.0f);
    SetThePalette(sprites, 1, 1.0f);
    sprites.ColorQuad(x, y + 1.0f, w, 3.0f);
    SetThePalette(sprites, 2, 1.0f);
    sprites.ColorQuad(x, y + 4.0f, w, 1.0f);
    SetThePalette(sprites, 2, 1.0f);
    sprites.ColorQuad(x, bottom - 5.0f, w, 1.0f);
    SetThePalette(sprites, 1, 1.0f);
    sprites.ColorQuad(x, bottom - 4.0f, w, 3.0f);
    SetThePalette(sprites, 0, 1.0f);
    sprites.ColorQuad(x, bottom - 1.0f, w, 1.0f);
    SetThePalette(sprites, 0, 1.0f);
    sprites.ColorQuad(x, y, 1.0f, h);
    SetThePalette(sprites, 1, 1.0f);
    sprites.ColorQuad(x + 1.0f, y + 5.0f, 3.0f, h - 10.0f);
    SetThePalette(sprites, 2, 1.0f);
    sprites.ColorQuad(x + 4.0f, y + 1.0f, 1.0f, h - 2.0f);
    SetThePalette(sprites, 2, 1.0f);
    sprites.ColorQuad(right - 5.0f, y + 1.0f, 1.0f, h - 2.0f);
    SetThePalette(sprites, 1, 1.0f);
    sprites.ColorQuad(right - 4.0f, y + 5.0f, 3.0f, h - 10.0f);
    SetThePalette(sprites, 0, 1.0f);
    sprites.ColorQuad(right - 1.0f, y, 1.0f, h);
    SetThePalette(sprites, 4, 1.0f);
    sprites.ColorQuad(x + 2.0f, y + 2.0f, 1.0f, 1.0f);
    sprites.ColorQuad(right - 3.0f, y + 2.0f, 1.0f, 1.0f);
    sprites.ColorQuad(x + 2.0f, bottom - 3.0f, 1.0f, 1.0f);
    if (!frame.resizable)
        sprites.ColorQuad(right - 3.0f, bottom - 3.0f, 1.0f, 1.0f);
}

void DrawTheShadow(Render::SpriteBatch& sprites, const OldFrameView& frame)
{
    SetThePalette(sprites, ShadowIndex, 1.0f);
    const float height = ToFloat(frame.height) - (frame.border ? ShadowCut : 0.0f);
    sprites.ColorQuad(ToFloat(frame.left), ToFloat(frame.top) + ShadowDrop, ToFloat(frame.width), height);
}

void DrawTheTitleEdges(Render::SpriteBatch& sprites, const OldFrameView& frame)
{
    const float x = ToFloat(frame.left);
    const float y = ToFloat(frame.top);
    const float w = ToFloat(frame.width);
    const float right = x + w;
    Quad(sprites, WindowTitleSlot, x + TitleBarX, y + TitleBarY, w - TitleBarCut, TitleBarHeight, 0.0f, 0.0f, 1.0f,
         TitleBarDv);
    SetThePalette(sprites, frame.dim ? 10 : 8, 1.0f);
    sprites.ColorQuad(x + TitleEdgeLeft, y + TitleEdgeTop, 1.0f, 1.0f);
    SetThePalette(sprites, frame.dim ? 10 : 9, 1.0f);
    sprites.ColorQuad(x + TitleEdgeLeft, y + TitleEdgeMiddle, 1.0f, TitleEdgeLength);
    SetThePalette(sprites, 10, 1.0f);
    sprites.ColorQuad(x + TitleEdgeLeft, y + TitleEdgeBottom, 1.0f, 1.0f);
    SetThePalette(sprites, 11, 1.0f);
    sprites.ColorQuad(right - TitleEdgeRight, y + TitleEdgeTop, 1.0f, 1.0f);
    SetThePalette(sprites, 12, 1.0f);
    sprites.ColorQuad(right - TitleEdgeRight, y + TitleEdgeMiddle, 1.0f, TitleEdgeLength);
    SetThePalette(sprites, 13, 1.0f);
    sprites.ColorQuad(right - TitleEdgeRight, y + TitleEdgeBottom, 1.0f, 1.0f);
}

// 0x492460's gray: the mouse one (1, or 0.6 with the click), otherwise 0.8.
void TitleButtonGray(Render::SpriteBatch& sprites, const std::string& kind)
{
    if (kind == "normal")
        Gray(sprites, IdleGray);
    else
        Gray(sprites, kind == "apretado" ? PressedGray : 1.0f);
}

void DrawTheTitleButtons(Render::SpriteBatch& sprites, const OldFrameView& frame)
{
    const float w = ToFloat(frame.width);
    const float right = ToFloat(frame.left) + w;
    const float buttonY = ToFloat(frame.top) + TitleButtonY;
    if (frame.minimizeShown)
    {
        TitleButtonGray(sprites, frame.minimizeKind);
        const float from = frame.stretchShown ? MinimizeWithStretchX : MinimizeAloneX;
        Quad(sprites, WindowTitleButtonsSlot, ToFloat(frame.left) + w - from, buttonY, TitleButtonSize, TitleButtonSize,
             0.0f, 0.0f, TitleButtonUv, TitleButtonUv);
    }
    if (frame.stretchShown)
    {
        TitleButtonGray(sprites, frame.stretchKind);
        Quad(sprites, WindowTitleButtonsSlot, right - StretchButtonX, buttonY, TitleButtonSize, TitleButtonSize,
             TitleButtonUv, frame.stretched ? TitleButtonUv : 0.0f, TitleButtonUv, TitleButtonUv);
    }
    TitleButtonGray(sprites, frame.closeKind);
    Quad(sprites, WindowTitleButtonsSlot, right - CloseButtonX, buttonY, TitleButtonSize, TitleButtonSize, 0.0f,
         TitleButtonUv, TitleButtonUv, TitleButtonUv);
}

void DrawTheTitle(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const OldFrameView& frame)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, 2, 1.0f);
    sprites.ColorQuad(ToFloat(frame.left) + TitleLineX, ToFloat(frame.top) + TitleLineY,
                      ToFloat(frame.width) - TitleLineCut, 1.0f);
    WhiteWithTexture(sprites);
    DrawTheShownText(text, frame.title);
    DrawTheTitleButtons(sprites, frame);
    sprites.SetColor(Render::Color{});
}
} // namespace

void BeginTheFrameDrawing(Render::SpriteBatch& sprites, const OldFrameView& frame)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (frame.shadow)
        DrawTheShadow(sprites, frame);
    WhiteWithTexture(sprites);
}

void FinishTheFrameDrawing(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const OldFrameView& frame)
{
    if (frame.dim)
        Gray(sprites, DimGray);
    if (frame.border)
    {
        if (frame.titled)
            DrawTheTitleEdges(sprites, frame);
        DrawTheEdges(sprites, frame);
        WhiteWithTexture(sprites);
    }
    if (frame.titled)
        DrawTheTitle(sprites, text, frame);
    if (frame.resizable)
        Quad(sprites, WindowResizeSlot, ToFloat(frame.left) + ToFloat(frame.width) - ResizeGripInset,
             ToFloat(frame.top + frame.height) - ResizeGripInset, ResizeGripSize, ResizeGripSize, 0.0f, 0.0f,
             ResizeGripUv, ResizeGripUv);
    if (frame.dim)
    {
        sprites.SetColor(Render::Color{});
        sprites.SetBlend(Render::BlendMode::Opaque);
    }
}

std::string EncodeTheShownText(const OldText& shown)
{
    // The view holds UTF-8; the game's bytes are what 0x5542f0 draws.
    return Core::EncodeWindows1252Xp(shown.text).value_or(std::string());
}

void DrawTheShownText(Render::Frame::ITextDrawer& text, const OldText& shown)
{
    const std::string bytes = EncodeTheShownText(shown);
    if (bytes.empty())
        return;
    text.Draw(shown.left, shown.top, bytes, Render::Text::TextStyle{.font = shown.font, .colors = shown.colors});
}

namespace
{
void DrawTheMessageBox(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const MessageBoxView& box)
{
    for (const OldText& line : box.lines)
        DrawTheShownText(text, line);
    for (std::int32_t at = 0; at < box.buttonCount; ++at)
        OldDraw::DrawTheShownButton(sprites, text, Render::Text::FontKind::Normal,
                                    box.buttons[static_cast<std::size_t>(at)]);
}
} // namespace

void DrawTheEditFieldView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const EditFieldView& field)
{
    if (!field.shown)
        return;
    // The font the DC had when the view was made: a later view may have left another in the game's. The drawing paints
    // the text in the EDIT's own ink (InkOf) and never reads the DC's colors, so those stay empty.
    Render::Text::FontKind font = field.edit.dcFont;
    Render::Text::TextColors colors{};
    const OldWindowDrawContext context{.sprites = sprites, .text = text, .dcFont = font, .textColors = colors};
    OldDraw::DrawTheShownEdit(context, *field.field, field.edit, field.focused);
    if (field.bar)
        OldDraw::DrawTheShownEditBar(sprites, *field.bar);
}

namespace
{
void DrawTheAddFriendBox(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const AddFriendBoxView& box)
{
    for (const OldButtonView& button : box.buttons)
        OldDraw::DrawTheShownButton(sprites, text, Render::Text::FontKind::Normal, button);
    sprites.SetBlend(Render::BlendMode::Alpha);
    DrawTheEditFieldView(sprites, text, box.field);
    sprites.SetBlend(Render::BlendMode::Opaque);
}
} // namespace

void DrawTheOldWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const OldWindowView& view)
{
    BeginTheFrameDrawing(sprites, view.frame);
    if (const auto* box = std::get_if<MessageBoxView>(&view.content))
        DrawTheMessageBox(sprites, text, *box);
    else if (const auto* add = std::get_if<AddFriendBoxView>(&view.content))
        DrawTheAddFriendBox(sprites, text, *add);
    else if (const auto* friends = std::get_if<FriendsWindowView>(&view.content))
        DrawTheFriendsWindowView(sprites, text, *friends);
    else if (const auto* chat = std::get_if<ChatWindowView>(&view.content))
        DrawTheChatWindowView(sprites, text, *chat);
    else if (const auto* read = std::get_if<LetterReadView>(&view.content))
        DrawTheReadWindowView(sprites, text, *read);
    else if (const auto* write = std::get_if<LetterWriteView>(&view.content))
        DrawTheWriteWindowView(sprites, text, *write);
    else if (const auto* list = std::get_if<WindowListView>(&view.content))
        DrawTheWindowListView(sprites, text, *list);
    FinishTheFrameDrawing(sprites, text, view.frame);
}
} // namespace Client::Ui
