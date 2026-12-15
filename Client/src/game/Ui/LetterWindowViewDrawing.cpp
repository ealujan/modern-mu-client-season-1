#include "Ui/LetterWindowViewDrawing.h"

#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Ui/FriendWindowViewDrawing.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindowViewDrawing.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace Client::Ui
{
namespace
{
using Math::F32;
using OldDraw::SetThePalette;
using OldDraw::WhiteWithTexture;

// 0x491960's indices.
constexpr std::int32_t EdgeIndex = 1;
constexpr std::int32_t LineIndex = 2;
constexpr std::int32_t BlackIndex = 7;
// 0x491ba0: the palette 2 edges at x and x + 4 (0x6b8a44), and the palette 1 middle, 3 wide (0x40400000), at x + 1
// (0x6b87d4).
constexpr double SeparatorFarEdge = 4.0;
constexpr double SeparatorMiddleX = 1.0;
constexpr float SeparatorMiddleWidth = 3.0f;
// 0x4a5490: the 0x491960 indices of the background (the shadow, with its 179) and the edge. 0x4a5750: win_mark.tga
// (0x64c) of 4 x 6 (0, 0, 0.5, 0.75) with glColor3f(255, 0, 0) and then glColor3f(255, 255, 255).
constexpr std::int32_t ListBackIndex = 3;
constexpr std::int32_t ListEdgeIndex = 15;
constexpr std::uint16_t MarkSlot = 0x64c;
constexpr float MarkWidth = 4.0f;
constexpr float MarkHeight = 6.0f;
constexpr float MarkDu = 0.5f;
constexpr float MarkDv = 0.75f;
constexpr float FullColor = 255.0f;
// 0x4a5120: win_letter.jpg (0x64d) of 15 x 9 with 0.9375 x 0.5625; win_man.jpg (0x64e) of 25 x 14 with 0.78125 x
// 0.4375 (with the friends window, from v = 0.4375); win_push.jpg (0x64f) with w / 64 and h / 32 (0x6ba064 and
// 0x6b8880). The man and the letter at (x + 7, y + 3) and (x + 0x24, y + 7) with the friends window, and at (x + 4,
// y + 2) and (x + 0x21, y + 5) without it.
constexpr std::uint16_t LetterSlot = 0x64d;
constexpr std::uint16_t ManSlot = 0x64e;
constexpr std::uint16_t PushSlot = 0x64f;
constexpr float LetterWidth = 15.0f;
constexpr float LetterHeight = 9.0f;
constexpr float LetterDu = 0.9375f;
constexpr float LetterDv = 0.5625f;
constexpr float ManWidth = 25.0f;
constexpr float ManHeight = 14.0f;
constexpr float ManDu = 0.78125f;
constexpr float ManDv = 0.4375f;
constexpr float PushDu = 0.015625f;
constexpr float PushDv = 0.03125f;
constexpr std::int32_t ManOpenX = 7;
constexpr std::int32_t ManOpenY = 3;
constexpr std::int32_t LetterOpenX = 0x24;
constexpr std::int32_t LetterOpenY = 7;
constexpr std::int32_t ManClosedX = 4;
constexpr std::int32_t ManClosedY = 2;
constexpr std::int32_t LetterClosedX = 0x21;
constexpr std::int32_t LetterClosedY = 5;
// 0x493fc0: the black below the lines, 15 high (0x41700000).
constexpr float ChatBarHeight = 15.0f;
// 0x499d60: the portrait's side line, 19 high (0x41980000), the buttons' black, 18 (0x41900000), and the header's, 14
// (0x41600000).
constexpr float PortraitLineHeight = 19.0f;
constexpr float ButtonsBarHeight = 18.0f;
constexpr float HeaderBarHeight = 14.0f;
// 0x498480: the black of the two rows, 29 high (0x41e80000), and the buttons', 19 (0x41980000).
constexpr float WriteHeaderHeight = 29.0f;
constexpr float WriteBottomHeight = 19.0f;

// 0x460550's row: with the alpha blend, the name and the text, and without it after.
void DrawTheChatLineView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const ChatLineView& line)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    DrawTheShownText(text, line.name);
    DrawTheShownText(text, line.text);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

// 0x491ba0(x, y, h): the line between two lists, without changing the blend.
void DrawTheListSeparator(Render::SpriteBatch& sprites, const ListSeparatorView& line)
{
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(line.left, line.top, 1.0f, line.height);
    sprites.ColorQuad(F32(static_cast<double>(line.left) + SeparatorFarEdge), line.top, 1.0f, line.height);
    SetThePalette(sprites, EdgeIndex, 1.0f);
    sprites.ColorQuad(F32(static_cast<double>(line.left) + SeparatorMiddleX), line.top, SeparatorMiddleWidth,
                      line.height);
}

// 0x465770's row: with the alpha blend, the line, and without it after.
void DrawTheBodyRowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const OldText& line)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    DrawTheShownText(text, line);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheButtonViews(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                        const std::vector<OldButtonView>& buttons)
{
    for (const OldButtonView& button : buttons)
        OldDraw::DrawTheShownButton(sprites, text, Render::Text::FontKind::Normal, button);
}

// The palette 2 line and the palette 7 black at the same left, `width` and tops.
void DrawTheLineAndBar(Render::SpriteBatch& sprites, float left, float width, float lineTop, float barTop,
                       float barHeight)
{
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(left, lineTop, width, 1.0f);
    SetThePalette(sprites, BlackIndex, 1.0f);
    sprites.ColorQuad(left, barTop, width, barHeight);
}

void DrawTheChatRowInTheList(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                             const ChatRowInListView& row, float blink)
{
    if (!row.kind.empty())
    {
        sprites.SetBlend(Render::BlendMode::Alpha);
        SetThePalette(sprites, row.paletteIndex, blink);
        sprites.ColorQuad(row.bandLeft, row.bandTop, row.bandWidth, row.bandHeight);
        WhiteWithTexture(sprites);
    }
    DrawTheShownText(text, row.text);
    if (!row.marked)
        return;
    sprites.SetColor(Render::Color{.red = FullColor, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f});
    OldDraw::Quad(sprites, MarkSlot, row.markLeft, row.markTop, MarkWidth, MarkHeight, 0.0f, 0.0f, MarkDu, MarkDv);
    sprites.SetColor(Render::Color{.red = FullColor, .green = FullColor, .blue = FullColor, .alpha = 1.0f});
}
} // namespace

void DrawTheChatWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const ChatWindowView& view)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    OldDraw::DrawTheListFrame(sprites, view.linesFrame);
    sprites.SetColor(Render::Color{});
    for (const ChatLineView& line : view.lines)
        DrawTheChatLineView(sprites, text, line);
    if (view.members)
        DrawTheFriendListView(sprites, text, *view.members);
    if (view.invites)
    {
        DrawTheFriendListView(sprites, text, *view.invites);
        sprites.SetBlend(Render::BlendMode::Alpha);
        DrawTheListSeparator(sprites, *view.invitesSeparator);
    }
    if (view.membersSeparator)
        DrawTheListSeparator(sprites, *view.membersSeparator);
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(view.bottom.left, view.bottom.lineTop, view.bottom.width, 1.0f);
    SetThePalette(sprites, BlackIndex, 1.0f);
    sprites.ColorQuad(view.bottom.left, view.bottom.barTop, view.bottom.width, ChatBarHeight);
    WhiteWithTexture(sprites);
    OldDraw::DrawTheShownButton(sprites, text, Render::Text::FontKind::Normal, view.inviteButton);
    DrawTheEditFieldView(sprites, text, view.field);
    if (view.sendShown)
        OldDraw::DrawTheShownButton(sprites, text, Render::Text::FontKind::Normal, view.sendButton);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheReadWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const LetterReadView& view)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    OldDraw::DrawTheListFrame(sprites, view.bodyFrame);
    sprites.SetColor(Render::Color{});
    for (const OldText& line : view.body)
        DrawTheBodyRowView(sprites, text, line);
    if (view.portraitSide)
    {
        SetThePalette(sprites, LineIndex, 1.0f);
        sprites.ColorQuad(view.portraitLineLeft, view.buttonsBarTop, 1.0f, PortraitLineHeight);
    }
    DrawTheLineAndBar(sprites, view.left, view.buttonsWidth, view.buttonsLineTop, view.buttonsBarTop, ButtonsBarHeight);
    DrawTheLineAndBar(sprites, view.left, view.width, view.headerLineTop, view.headerTop, HeaderBarHeight);
    WhiteWithTexture(sprites);
    DrawTheShownText(text, view.header);
    DrawTheButtonViews(sprites, text, view.buttons);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheWriteWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const LetterWriteView& view)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, BlackIndex, 1.0f);
    sprites.ColorQuad(view.left, view.headerTop, view.width, WriteHeaderHeight);
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(view.left, view.headerLine1Top, view.width, 1.0f);
    sprites.ColorQuad(view.left, view.headerLine2Top, view.width, 1.0f);
    SetThePalette(sprites, BlackIndex, 1.0f);
    sprites.ColorQuad(view.left, view.bottomTop, view.width, WriteBottomHeight);
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(view.left, view.bottomTop, view.width, 1.0f);
    WhiteWithTexture(sprites);
    DrawTheBoxedTextView(text, view.toLabel);
    DrawTheBoxedTextView(text, view.subjectLabel);
    DrawTheEditFieldView(sprites, text, view.to);
    DrawTheEditFieldView(sprites, text, view.subject);
    DrawTheEditFieldView(sprites, text, view.body);
    sprites.SetBlend(Render::BlendMode::Opaque);
    DrawTheButtonViews(sprites, text, view.buttons);
}

void DrawTheWindowListView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const WindowListView& view)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (view.chatsShown)
    {
        SetThePalette(sprites, ListBackIndex, view.blink);
        sprites.ColorQuad(view.left, view.top, view.width, view.height);
        SetThePalette(sprites, ListEdgeIndex, view.blink);
        sprites.ColorQuad(view.left, view.top, view.width, 1.0f);
        sprites.ColorQuad(view.left, view.top, 1.0f, view.height);
        sprites.ColorQuad(view.rightEdgeLeft, view.top, 1.0f, view.height);
        sprites.ColorQuad(view.left, view.bottomEdgeTop, view.width, 1.0f);
        WhiteWithTexture(sprites);
        for (const ChatRowInListView& row : view.rows)
            DrawTheChatRowInTheList(sprites, text, row, view.blink);
    }
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheFriendIconsView(Render::SpriteBatch& sprites, const FriendIconsView& view)
{
    const std::int32_t x = view.left;
    const std::int32_t y = view.top;
    if (view.friendsOpen)
    {
        // FILD and FMUL of the floats: w / 64 and h / 32, exact.
        const auto width = static_cast<float>(view.width);
        const auto height = static_cast<float>(view.height);
        OldDraw::Quad(sprites, PushSlot, static_cast<float>(x), static_cast<float>(y), width, height, 0.0f, 0.0f,
                      width * PushDu, height * PushDv);
        if (view.manLit)
            OldDraw::Quad(sprites, ManSlot, static_cast<float>(x + ManOpenX), static_cast<float>(y + ManOpenY),
                          ManWidth, ManHeight, 0.0f, ManDv, ManDu, ManDv);
    }
    else if (view.manLit)
        OldDraw::Quad(sprites, ManSlot, static_cast<float>(x + ManClosedX), static_cast<float>(y + ManClosedY),
                      ManWidth, ManHeight, 0.0f, 0.0f, ManDu, ManDv);
    if (!view.letterShown)
        return;
    const std::int32_t letterX = x + (view.friendsOpen ? LetterOpenX : LetterClosedX);
    const std::int32_t letterY = y + (view.friendsOpen ? LetterOpenY : LetterClosedY);
    OldDraw::Quad(sprites, LetterSlot, static_cast<float>(letterX), static_cast<float>(letterY), LetterWidth,
                  LetterHeight, 0.0f, 0.0f, LetterDu, LetterDv);
}
} // namespace Client::Ui
