#include "Ui/FriendWindowViewDrawing.h"

#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindowViewDrawing.h"

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace Client::Ui
{
namespace
{
using OldDraw::SetThePalette;
using OldDraw::ToFloat;
using OldDraw::WhiteWithTexture;

// 0x491960's indices.
constexpr std::int32_t BlackIndex = 7;
constexpr std::int32_t LineIndex = 2;
constexpr std::int32_t ColumnBarIndex = 5;
constexpr std::int32_t ColumnTickIndex = 14;
// 0x4a2620: the 20-high band (0x41a00000) above the inner area and the three 0x35 x 0x13 headers.
constexpr float HeaderBarHeight = 20.0f;
constexpr std::int32_t HeaderWidth = 0x35;
constexpr std::int32_t HeaderHeight = 0x13;
// 0x49cc20: the columns' band of 16 (0x41800000), and the mark of 10 (0x41200000) of the lines between the columns.
constexpr float ColumnBarHeight = 16.0f;
constexpr float TickHeight = 10.0f;
// 0x4a0a30 and 0x4641f0: win_mail.tga (0x64b), 13 x 9 from the top (0, 0, 0.8125 and 0.28125); a read letter's, 13 x 10
// from 0.28125 with 0.3125 of height.
constexpr std::uint16_t MailSlot = 0x64b;
constexpr float MailWidth = 13.0f;
constexpr float MailHeight = 9.0f;
constexpr float MailDu = 0.8125f;
constexpr float MailDv = 0.28125f;
constexpr float OpenedMailHeight = 10.0f;
constexpr float OpenedMailV = 0.28125f;
constexpr float OpenedMailDv = 0.3125f;

// The text in a box of columns: from its column, `width` wide.
void DrawTheBoxedText(Render::Frame::ITextDrawer& text, const OldBoxedText& boxed)
{
    if (!boxed.drawn)
        return;
    const std::string bytes = EncodeTheShownText(boxed.text);
    text.DrawColumns(boxed.text.left, boxed.text.top, bytes,
                     Render::Text::TextStyle{.font = boxed.text.font, .colors = boxed.text.colors}, boxed.firstColumn,
                     boxed.width);
}

void DrawTheLetterRowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const LetterRowView& row)
{
    OldDraw::DrawTheShownRowBand(sprites, row.band);
    OldDraw::DrawTheCheckbox(sprites, row.checkboxLeft, row.checkboxTop, row.selected);
    if (row.read)
        OldDraw::Quad(sprites, MailSlot, ToFloat(row.mailLeft), ToFloat(row.mailTop), MailWidth, OpenedMailHeight, 0.0f,
                      OpenedMailV, MailDu, OpenedMailDv);
    else
        OldDraw::Quad(sprites, MailSlot, ToFloat(row.mailLeft), ToFloat(row.mailTop), MailWidth, MailHeight, 0.0f, 0.0f,
                      MailDu, MailDv);
    DrawTheBoxedText(text, row.sender);
    DrawTheBoxedText(text, row.date);
    DrawTheBoxedText(text, row.subject);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheWindowRowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const WindowRowView& row)
{
    OldDraw::DrawTheShownRowBand(sprites, row.band);
    DrawTheShownText(text, row.title);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

// The list 0x47a810 draws: the bar, the white, and the rows.
template <typename Row, typename DrawRow>
void DrawTheList(Render::SpriteBatch& sprites, const OldListFrame& frame, const std::vector<Row>& rows,
                 const DrawRow& drawRow)
{
    OldDraw::DrawTheListFrame(sprites, frame);
    sprites.SetColor(Render::Color{});
    for (const Row& row : rows)
        drawRow(row);
}

// The start of 0x49cc20 and 0x49e7f0: the black under the list, then the white with texture.
void DrawTheTabBottom(Render::SpriteBatch& sprites, const TabChromeView& chrome)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, BlackIndex, 1.0f);
    sprites.ColorQuad(chrome.bottomLeft, chrome.bottomTop, chrome.bottomWidth, chrome.bottomHeight);
    WhiteWithTexture(sprites);
}

// The palette 2 line, the columns' band (the 5) and the line over the buttons.
void DrawTheColumnBar(Render::SpriteBatch& sprites, const TabChromeView& chrome)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(chrome.barLeft, chrome.barLineTop, chrome.barWidth, 1.0f);
    SetThePalette(sprites, ColumnBarIndex, 1.0f);
    sprites.ColorQuad(chrome.barLeft, chrome.barTop, chrome.barWidth, ColumnBarHeight);
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(chrome.barLeft, chrome.barLowerLineTop, chrome.barWidth, 1.0f);
}

// The lines between the columns (in the palette the band left) and their marks (the 14), and the white.
void DrawTheColumnMarks(Render::SpriteBatch& sprites, const ColumnMarksView& marks)
{
    for (const float left : marks.separatorLefts)
        sprites.ColorQuad(left, marks.separatorTop, 1.0f, marks.separatorHeight);
    SetThePalette(sprites, ColumnTickIndex, 1.0f);
    for (const float left : marks.separatorLefts)
        sprites.ColorQuad(left, marks.tickTop, 1.0f, TickHeight);
    WhiteWithTexture(sprites);
}

void DrawTheButtons(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                    const std::vector<OldButtonView>& buttons)
{
    for (const OldButtonView& button : buttons)
        OldDraw::DrawTheShownButton(sprites, text, Render::Text::FontKind::Normal, button);
}

void DrawTheFriendsTab(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const FriendsTabView& tab)
{
    DrawTheTabBottom(sprites, tab.chrome);
    sprites.SetBlend(Render::BlendMode::Opaque);
    DrawTheList(sprites, tab.frame, tab.rows,
                [&](const FriendRowView& row) { DrawTheFriendRowView(sprites, text, row); });
    DrawTheButtons(sprites, text, tab.buttons);
    DrawTheColumnBar(sprites, tab.chrome);
    DrawTheColumnMarks(sprites, tab.marks);
    for (const OldText& title : tab.titles)
        DrawTheShownText(text, title);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheWindowsTab(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const WindowsTabView& tab)
{
    DrawTheTabBottom(sprites, tab.chrome);
    DrawTheList(sprites, tab.frame, tab.rows,
                [&](const WindowRowView& row) { DrawTheWindowRowView(sprites, text, row); });
    DrawTheButtons(sprites, text, tab.buttons);
    DrawTheColumnBar(sprites, tab.chrome);
    WhiteWithTexture(sprites);
    sprites.SetBlend(Render::BlendMode::Alpha);
    DrawTheShownText(text, tab.title);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheLettersTab(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const LettersTabView& tab)
{
    DrawTheTabBottom(sprites, tab.chrome);
    sprites.SetBlend(Render::BlendMode::Opaque);
    DrawTheList(sprites, tab.frame, tab.rows,
                [&](const LetterRowView& row) { DrawTheLetterRowView(sprites, text, row); });
    DrawTheColumnBar(sprites, tab.chrome);
    DrawTheColumnMarks(sprites, tab.marks);
    OldDraw::DrawTheCheckbox(sprites, tab.allCheckboxLeft, tab.allCheckboxTop, tab.allChecked);
    OldDraw::Quad(sprites, MailSlot, ToFloat(tab.mailLeft), ToFloat(tab.mailTop), MailWidth, MailHeight, 0.0f, 0.0f,
                  MailDu, MailDv);
    for (const OldText& title : tab.titles)
        DrawTheShownText(text, title);
    sprites.SetBlend(Render::BlendMode::Opaque);
    DrawTheButtons(sprites, text, tab.buttons);
}
} // namespace

void DrawTheFriendRowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const FriendRowView& row)
{
    OldDraw::DrawTheShownRowBand(sprites, row.band);
    DrawTheShownText(text, row.name);
    DrawTheShownText(text, row.place);
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void DrawTheFriendListView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const FriendListView& list)
{
    DrawTheList(sprites, list.frame, list.rows,
                [&](const FriendRowView& row) { DrawTheFriendRowView(sprites, text, row); });
}

void DrawTheFriendsWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                              const FriendsWindowView& view)
{
    if (const auto* tab = std::get_if<FriendsTabView>(&view.tab))
        DrawTheFriendsTab(sprites, text, *tab);
    else if (const auto* windows = std::get_if<WindowsTabView>(&view.tab))
        DrawTheWindowsTab(sprites, text, *windows);
    else if (const auto* letters = std::get_if<LettersTabView>(&view.tab))
        DrawTheLettersTab(sprites, text, *letters);
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, BlackIndex, 1.0f);
    sprites.ColorQuad(view.bandLeft, view.bandTop, view.bandWidth, HeaderBarHeight);
    OldDraw::DrawTheTabHeaders(sprites, view.headersLeft, view.headersTop, HeaderWidth, HeaderHeight,
                               static_cast<std::int32_t>(view.titles.size()), view.current);
    SetThePalette(sprites, LineIndex, 1.0f);
    sprites.ColorQuad(view.lineLeft, view.lineTop, view.lineWidth, 1.0f);
    WhiteWithTexture(sprites);
    for (const OldText& title : view.titles)
        DrawTheShownText(text, title);
    DrawTheShownText(text, view.stateText);
    OldDraw::DrawTheCheckbox(sprites, view.stateCheckbox.left, view.stateCheckbox.top, view.stateCheckbox.checked);
}
} // namespace Client::Ui
