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
} // namespace Client::Ui
