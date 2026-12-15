#include "Ui/FriendWindowsDraw.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"
#include "Core/Windows1252.h"
#include "Ui/FriendModel.h"
#include "Ui/FriendWindowViewDrawing.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/FriendWindows.h"
#include "Ui/LetterModel.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindowSteps.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"
#include "Ui/KitColors.h"
#include "Crt/SprintfFormat.h"
#include "Ui/UiTexts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Ui
{
namespace
{
using Ui::OldDraw::RatioX;
using Ui::OldDraw::RatioY;
using Ui::OldDraw::ToFloat;
using Ui::OldDraw::Truncate;

// The Text.bmd texts (the address − 0x76bd1dc, divided by 300): the friend list's columns (0x7707e58 and 0x7707f84)
// and the window list's (0x7708434), the state button (0x7708ec0) and a friend's place: offline with 0xff, 0xfe and
// 0xfc (0x7709370), 0xfd (0x77095c8) or the server + 1 (0x77096f4, a format).
constexpr std::size_t NameColumnText = 1021;
constexpr std::size_t PlaceColumnText = Texts::CurrentPlaceText;
constexpr std::size_t WindowColumnText = 1026;
constexpr std::size_t StateButtonText = Texts::ConversationRefusedText;
constexpr std::size_t OfflinePlaceText = 1039;
constexpr std::size_t FdPlaceText = 1041;
constexpr std::size_t ServerPlaceText = 1042;
constexpr std::uint8_t FdState = 0xfd;
constexpr std::uint8_t FeState = 0xfe;
constexpr std::uint8_t FfState = 0xff;
// 0x6c8e5c's colors: the white of the header on view or under the mouse and that of the others.
constexpr Render::PackedColor LitColor = Ui::KitColors::White;
constexpr Render::PackedColor DimColor = Ui::KitColors::Pearl;
// 0x4a2620: the headers at y + 2 and the palette 2 line from x + 0x9f, 0x12 below them.
constexpr std::int32_t HeaderY = 2;
constexpr std::int32_t HeaderLineX = 0x9f;
constexpr std::int32_t HeaderLineBelow = 0x12;
// The titles, centered with ((52 − cx / rx) + 0.5) · 0.5 (0x6ba060) and ((24 − cy / ry) + 0.5) · 0.5 (0x6b8800) at
// x + 0, x + 0x36 and x + 0x6b: one point right of their header, except the first.
constexpr std::array<std::int32_t, FriendsTabCount> HeaderTextX{0, 0x36, 0x6b};
constexpr double HeaderTextWidth = 52.0;
constexpr double HeaderTextHeight = 24.0;
constexpr double Half = Math::HalfAsDouble;
// The state button's text, 2 before the right edge (0x6b8818), and the checkbox 14 (0x6b881c) and 1 (0x6b87d4)
// further left and 1 higher.
constexpr double StateTextInset = 2.0;
constexpr double CheckboxGap = 14.0;
constexpr double One = 1.0;
// 0x49cc20 and 0x49e7f0: the black under the list from 0x12 below its height (with 18 less, 0x6b886c); the columns'
// band with its line below; the line over the buttons, 0x11 below the list's height.
constexpr std::int32_t BelowTheList = 0x12;
constexpr double BelowTheListCut = 18.0;
constexpr std::int32_t ColumnLineY = 0x10;
constexpr std::int32_t ListLineBelow = 0x11;
// 0x49cc20: the line between the columns from y + 0x11 with 22 and 17 less height (0x6b8820 and 0x6b8868), and its
// mark on the band from y + 3.
constexpr std::int32_t SeparatorY = 0x11;
constexpr double SeparatorCut = 22.0;
constexpr double SeparatorCutAgain = 17.0;
constexpr std::int32_t TickY = 3;
// The column titles at (x + 4, y + 3) and (x + 8, y + 3); the mouse takes them as 0x13 high.
constexpr std::int32_t ColumnTextX = 4;
constexpr std::int32_t WindowColumnTextX = 8;
constexpr std::int32_t ColumnTextY = 3;
constexpr std::int32_t ColumnHeight = 0x13;
// 0x461cd0 and 0x462a60: the name at x + 3 and the place 4 after the column; a window's title at x + 8.
constexpr std::int32_t FriendNameX = 3;
constexpr std::int32_t PlaceGap = 4;
constexpr std::int32_t WindowTitleX = 8;
// 0x4a0a30 (CL9 milestone 10): the letter list's column titles (0x770868c, 0x77087b8 and 0x77088e4).
constexpr std::size_t SenderColumnText = Texts::ReceptionDateText;
constexpr std::size_t DateColumnText = Texts::BlankText;
constexpr std::size_t SubjectColumnText = Texts::TitleText;
// 0x4a0a30 and 0x4641f0: the checkbox at x + 1 (the all one at y + 3, a letter's 1 above its row) and the envelope at
// x + 0xb; a read letter's (+0x134 at 1) is 2 above its row.
constexpr std::int32_t LetterCheckboxX = 1;
constexpr std::int32_t MailX = 0xb;
constexpr std::int32_t OpenedLetter = 1;
constexpr std::int32_t OpenedMailRise = 2;
// 0x4641f0: the name and the subject 4 after their column, in a box 4 smaller (0x6b8a44); the date from +0x115,
// without its first two characters.
constexpr std::int32_t LetterTextGap = 4;
constexpr double LetterBoxCut = 4.0;
constexpr std::size_t DateSkip = 2;
// 0x4670ba..0x4670d0: an empty text measures 0x6c7ae4's "0".
constexpr std::string_view EmptyTextMeasure = "0";

std::string TextAt(const Ui::OldWindowDrawView& view, std::size_t index)
{
    return view.texts != nullptr ? view.texts->At(index) : std::string();
}

using Math::F32;

// 0x461e31..0x461ebd: sprintf of the place text into the row's buffer.
std::string PlaceOf(const Ui::OldWindowDrawView& view, std::uint8_t state)
{
    if (state == FfState || state == FeState || state == AllOfflineState)
        return Crt::Sprintf(TextAt(view, OfflinePlaceText));
    if (state == FdState)
        return Crt::Sprintf(TextAt(view, FdPlaceText));
    return Crt::Sprintf(TextAt(view, ServerPlaceText), static_cast<std::int32_t>(state) + 1);
}

OldText TextHere(const Ui::OldWindowDrawContext& context, std::int32_t x, std::int32_t y, std::string_view bytes)
{
    return TextOfTheDc(context, x, y, bytes);
}

// 0x462a60, the window list's vtable + 0x80: the row and the title (sprintf "%s").
WindowRowView FillTheWindowRow(const Ui::OldWindowDrawContext& context, const Ui::OldWindow& tab, std::int32_t row,
                               std::size_t at, const Ui::OldWindowDrawView& view)
{
    const Ui::OldList& list = tab.tab.list;
    const std::size_t size = tab.tab.windows.size();
    WindowRowView shown;
    shown.band = FillTheRowBand(context, list, size, row, view.focusedList);
    shown.title =
        TextHere(context, list.base.x + WindowTitleX, Ui::ListRowY(list, size, row), tab.tab.windows[at].title);
    return shown;
}

// 0x465950(x, y, text, box, 0, 5, 0, 0x280) -> 0x467060 with mode 5 (0x4670df..0x4670fd): with a box, the text from its
// column 0 in a box of that width, cut on the right; without a box (0 or less), its own width. Empty and without a box
// it draws nothing (0x467077..0x467098).
OldBoxedText FillTheBoxedText(const Ui::OldWindowDrawContext& context, std::int32_t x, std::int32_t y,
                              std::string_view text, std::int32_t box)
{
    OldBoxedText shown;
    shown.text = TextHere(context, x, y, text);
    if (text.empty() && box == 0)
        return shown;
    const std::int32_t width = context.text.Measure(context.dcFont, text.empty() ? EmptyTextMeasure : text).width;
    shown.drawn = true;
    shown.width = box > 0 ? box : width;
    return shown;
}

// 0x465950(x, y, text, box, 0, 2, 0, 0x280) -> 0x467060 with mode 2: the text centered in the box.
OldBoxedText FillTheCenteredText(const Ui::OldWindowDrawContext& context, std::int32_t x, std::int32_t y,
                                 std::string_view text, std::int32_t box)
{
    OldBoxedText shown;
    shown.text = TextHere(context, x, y, text);
    if (text.empty() && box == 0)
        return shown;
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, context.dcFont, text, box);
    shown.drawn = true;
    shown.firstColumn = -placed.textColumn;
    shown.width = placed.width;
    return shown;
}

// 0x4641f0, the letter list's vtable + 0x80 (0x463190), at its y (the + 0x9c, 0x464190, equal to 0x461c70): the row,
// its checkbox, the envelope, the name (strncpy of 0xff) in its column's box (+0x134), the date centered in its own
// (+0x138) and the subject (+0x13) in what is left up to the bar, with 0x465950 directly: the boxes in pixels
// (ftol(width * rx)).
LetterRowView FillTheLetterRow(const Ui::OldWindowDrawContext& context, const Ui::OldWindow& tab, std::int32_t row,
                               std::size_t at, const Ui::OldWindowDrawView& view)
{
    const Ui::OldList& list = tab.tab.list;
    const std::size_t size = tab.tab.letters.size();
    LetterRowView shown;
    shown.band = FillTheRowBand(context, list, size, row, view.focusedList);
    const LetterEntry& entry = tab.tab.letters[at];
    const std::int32_t x = list.base.x;
    const std::int32_t y = Ui::ListRowY(list, size, row);
    shown.checkboxLeft = x + LetterCheckboxX;
    shown.checkboxTop = y - 1;
    shown.selected = entry.selected == 1;
    shown.read = entry.type == OpenedLetter;
    shown.mailLeft = x + MailX;
    shown.mailTop = shown.read ? y - OpenedMailRise : y - 1;
    const double rx = RatioX(context.sprites.Screen());
    const std::int32_t mark = list.headers;
    shown.sender = FillTheBoxedText(context, x + mark + LetterTextGap, y, entry.name,
                                    Truncate(static_cast<double>(list.nameWidth) * rx - LetterBoxCut));
    // strncpy from +0x115: the date (+0x113) without its first two characters (*inferred* for a shorter one).
    const std::string date = entry.date.size() > DateSkip ? entry.date.substr(DateSkip) : std::string();
    shown.date = FillTheCenteredText(context, x + mark + list.nameWidth, y, date,
                                     Truncate(static_cast<double>(list.placeWidth) * rx));
    const std::int32_t columns = mark + list.nameWidth + list.placeWidth;
    const std::int32_t rest = Truncate(static_cast<double>(list.base.width) - static_cast<double>(list.thumbWidth) -
                                       static_cast<double>(columns) - LetterBoxCut);
    shown.subject = FillTheBoxedText(context, x + columns + LetterTextGap, y, entry.subject,
                                     Truncate(static_cast<double>(rest) * rx));
    return shown;
}

// The start of 0x49cc20 and 0x49e7f0: the black under the list, down to the bottom edge, and the columns' band with its
// two lines (the friends tab places the first with ClientY(0x10); the windows tab, with ClientY(0) + 16 in float: the
// same).
TabChromeView ChromeOf(const Ui::OldWindow& tab)
{
    TabChromeView chrome;
    const std::int32_t listHeight = tab.tab.list.base.height;
    chrome.bottomLeft = ToFloat(Ui::Steps::ClientX(tab, 0));
    chrome.bottomTop = ToFloat(Ui::Steps::ClientY(tab, listHeight + BelowTheList));
    chrome.bottomWidth = ToFloat(Ui::Steps::ClientWidth(tab));
    chrome.bottomHeight =
        F32(static_cast<double>(Ui::Steps::ClientHeight(tab)) - static_cast<double>(listHeight) - BelowTheListCut);
    chrome.barLeft = chrome.bottomLeft;
    chrome.barWidth = chrome.bottomWidth;
    chrome.barLineTop = ToFloat(Ui::Steps::ClientY(tab, ColumnLineY));
    chrome.barTop = ToFloat(Ui::Steps::ClientY(tab, 0));
    chrome.barLowerLineTop = ToFloat(Ui::Steps::ClientY(tab, listHeight + ListLineBelow));
    return chrome;
}

// The tab's buttons (0x45b2e0), in their order.
std::vector<OldButtonView> FillTheTabButtons(const Ui::OldWindowDrawContext& context, const Ui::OldWindow& tab,
                                             const Ui::OldWindowDrawView& view)
{
    std::vector<OldButtonView> buttons;
    for (const Ui::OldButton& button : tab.tab.buttons)
        buttons.push_back(FillTheButton(button, context, view));
    return buttons;
}

// 0x49cf3c..0x49d099: a column's title, in white with the mouse over it or with the column's order (+0 of the model,
// 0x5763518), and otherwise with whatever color there is (the tab's buttons').
OldText FillTheColumnTitle(const Ui::OldWindowDrawContext& context, const Ui::OldWindowDrawView& view,
                           std::int32_t hitX, std::int32_t hitY, std::int32_t hitWidth, bool lit, std::int32_t textX,
                           std::int32_t textY, std::string_view text)
{
    if (!Ui::OldDraw::MouseIn(view, hitX, hitY, hitWidth, ColumnHeight) && !lit)
        return TextHere(context, textX, textY, text);
    context.textColors.text = LitColor;
    OldText title = TextHere(context, textX, textY, text);
    context.textColors.text = DimColor;
    return title;
}

// The rows of a list from the first in view, as 0x47a810 steps them (every row of the three lists returns 1): the DC in
// the normal font first.
template <typename Row, typename Make>
std::vector<Row> FillTheRows(const Ui::OldWindowDrawContext& context, const Ui::OldList& list, std::size_t size,
                             const Make& make)
{
    std::vector<Row> rows;
    std::size_t at = Ui::FirstShownInTheList(list);
    context.dcFont = Render::Text::FontKind::Normal;
    for (std::int32_t row = 0; row < list.rows && at < size; ++row, ++at)
        rows.push_back(make(row, at));
    return rows;
}

// 0x4a0a30, the letters tab's vtable + 0x14 (the placing at the start, the 8 to the list and to the four buttons and
// the 9 to the list, is in SettleTheFriendsForTheDraw).
LettersTabView FillTheLettersTab(const Ui::OldWindowManager& manager, Ui::OldWindow& tab,
                                 const Ui::OldWindowDrawContext& context, const Ui::OldWindowDrawView& view)
{
    LettersTabView shown;
    shown.chrome = ChromeOf(tab);
    Ui::OldList& list = tab.tab.list;
    const std::size_t size = tab.tab.letters.size();
    shown.frame = FrameOfTheList(list, size, view);
    shown.rows = FillTheRows<LetterRowView>(context, list, size, [&](std::int32_t row, std::size_t at)
                                            { return FillTheLetterRow(context, tab, row, at, view); });
    // 0x4a0c53..0x4a0e70: FILD of x and FIADD of the sum of the previous columns.
    const std::int32_t left = Ui::Steps::ClientX(tab, 0);
    const std::array<std::int32_t, 3> ends{list.headers, list.headers + list.nameWidth,
                                           list.headers + list.nameWidth + list.placeWidth};
    for (const std::int32_t end : ends)
        shown.marks.separatorLefts.push_back(ToFloat(left + end));
    shown.marks.separatorTop = ToFloat(Ui::Steps::ClientY(tab, SeparatorY));
    shown.marks.separatorHeight =
        F32(static_cast<double>(Ui::Steps::ClientHeight(tab)) - SeparatorCut - SeparatorCutAgain);
    shown.marks.tickTop = ToFloat(Ui::Steps::ClientY(tab, TickY));
    context.textColors = Render::Text::TextColors{.text = DimColor};
    shown.allCheckboxLeft = Ui::Steps::ClientX(tab, LetterCheckboxX);
    shown.allCheckboxTop = Ui::Steps::ClientY(tab, TickY);
    shown.allChecked = tab.tab.allChecked == 1;
    shown.mailLeft = Ui::Steps::ClientX(tab, MailX);
    shown.mailTop = Ui::Steps::ClientY(tab, TickY);
    const std::int32_t top = Ui::Steps::ClientY(tab, 0);
    const std::int32_t textX = Ui::Steps::ClientX(tab, ColumnTextX);
    const std::int32_t textY = Ui::Steps::ClientY(tab, ColumnTextY);
    const std::int32_t sort = manager.letterModel.sortMode;
    shown.titles[0] = FillTheColumnTitle(context, view, left + ends[0], top, list.nameWidth, sort == BySenderLetters,
                                         textX + ends[0], textY, TextAt(view, SenderColumnText));
    shown.titles[1] = FillTheColumnTitle(context, view, left + ends[1], top, list.placeWidth, sort == ByDateLetters,
                                         textX + ends[1], textY, TextAt(view, DateColumnText));
    shown.titles[2] =
        FillTheColumnTitle(context, view, left + ends[2], top, list.subjectWidth, sort == BySubjectLetters,
                           textX + ends[2], textY, TextAt(view, SubjectColumnText));
    shown.buttons = FillTheTabButtons(context, tab, view);
    return shown;
}

// 0x49cc20, the friends tab's vtable + 0x14 (the placing at the start is in SettleTheFriendsForTheDraw).
FriendsTabView FillTheFriendTab(const Ui::OldWindowManager& manager, Ui::OldWindow& tab,
                                const Ui::OldWindowDrawContext& context, const Ui::OldWindowDrawView& view)
{
    FriendsTabView shown;
    shown.chrome = ChromeOf(tab);
    Ui::OldList& list = tab.tab.list;
    const std::size_t size = tab.tab.friends.size();
    shown.frame = FrameOfTheList(list, size, view);
    shown.rows =
        FillTheRows<FriendRowView>(context, list, size, [&](std::int32_t row, std::size_t at)
                                   { return FillTheFriendRow(context, list, tab.tab.friends, row, at, view); });
    shown.buttons = FillTheTabButtons(context, tab, view);
    const std::int32_t left = Ui::Steps::ClientX(tab, 0);
    shown.marks.separatorLefts.push_back(F32(static_cast<double>(ToFloat(left)) + static_cast<double>(list.nameWidth)));
    shown.marks.separatorTop = ToFloat(Ui::Steps::ClientY(tab, SeparatorY));
    shown.marks.separatorHeight =
        F32(static_cast<double>(Ui::Steps::ClientHeight(tab)) - SeparatorCut - SeparatorCutAgain);
    shown.marks.tickTop = ToFloat(Ui::Steps::ClientY(tab, TickY));
    context.textColors.background = Render::PackedColor{};
    const std::int32_t top = Ui::Steps::ClientY(tab, 0);
    const std::int32_t textY = Ui::Steps::ClientY(tab, ColumnTextY);
    const std::int32_t sort = manager.friendModel.sortMode;
    shown.titles[0] = FillTheColumnTitle(context, view, left, top, list.nameWidth, sort == ByNameSort,
                                         Ui::Steps::ClientX(tab, ColumnTextX), textY, TextAt(view, NameColumnText));
    shown.titles[1] =
        FillTheColumnTitle(context, view, left + list.nameWidth, top, list.placeWidth, sort == ByStateSort,
                           Ui::Steps::ClientX(tab, ColumnTextX) + list.nameWidth, textY, TextAt(view, PlaceColumnText));
    return shown;
}

// 0x49e7f0, the windows tab's vtable + 0x14.
WindowsTabView FillTheWindowsTab(Ui::OldWindow& tab, const Ui::OldWindowDrawContext& context,
                                 const Ui::OldWindowDrawView& view)
{
    WindowsTabView shown;
    shown.chrome = ChromeOf(tab);
    Ui::OldList& list = tab.tab.list;
    const std::size_t size = tab.tab.windows.size();
    shown.frame = FrameOfTheList(list, size, view);
    shown.rows = FillTheRows<WindowRowView>(context, list, size, [&](std::int32_t row, std::size_t at)
                                            { return FillTheWindowRow(context, tab, row, at, view); });
    shown.buttons = FillTheTabButtons(context, tab, view);
    context.textColors = Render::Text::TextColors{.text = DimColor};
    shown.title = TextHere(context, Ui::Steps::ClientX(tab, WindowColumnTextX), Ui::Steps::ClientY(tab, ColumnTextY),
                           TextAt(view, WindowColumnText));
    return shown;
}

// ClientY(0) + ((24 - cy / ry) + 0.5) * 0.5, without truncating.
double HeaderTextTop(const Ui::OldWindow& window, const Render::Text::TextExtent& extent, Core::PixelSize screen)
{
    return static_cast<double>(Ui::Steps::ClientY(window, 0)) +
           ((HeaderTextHeight - static_cast<double>(extent.height) / RatioY(screen)) + Half) * Half;
}

// 0x4a2827..0x4a2a98: the three tabs' titles, if they have one, in white the one on view or under the mouse (+0xb4).
std::array<OldText, FriendsTabCount> FillTheHeaderTitles(const Ui::OldWindow& window,
                                                         const Ui::OldWindowDrawContext& context)
{
    std::array<OldText, FriendsTabCount> titles;
    const Core::PixelSize screen = context.sprites.Screen();
    for (std::size_t at = 0; at < FriendsTabCount; ++at)
    {
        const std::optional<std::string>& title = window.tabs[at].frame.title;
        if (!title)
            continue;
        const auto number = static_cast<std::int32_t>(at);
        const bool lit = window.friends.currentTab == number || window.friends.hoverTab == number;
        context.textColors.text = lit ? LitColor : DimColor;
        const Render::Text::TextExtent extent = context.text.Measure(context.dcFont, *title);
        const std::int32_t y = Truncate(HeaderTextTop(window, extent, screen));
        const std::int32_t x =
            Truncate(static_cast<double>(Ui::Steps::ClientX(window, HeaderTextX[at])) +
                     ((HeaderTextWidth - static_cast<double>(extent.width) / RatioX(screen)) + Half) * Half);
        titles[at] = TextHere(context, x, y, *title);
    }
    return titles;
}

// 0x4a2a9b..0x4a2bc6: the state button's text against the right edge and its checkbox to the left.
void FillTheStateButton(const Ui::OldWindowManager& manager, const Ui::OldWindow& window,
                        const Ui::OldWindowDrawContext& context, const Ui::OldWindowDrawView& view,
                        FriendsWindowView& shown)
{
    const Core::PixelSize screen = context.sprites.Screen();
    const std::string label = TextAt(view, StateButtonText);
    context.textColors.text = DimColor;
    const Render::Text::TextExtent extent = context.text.Measure(context.dcFont, label);
    const double right = static_cast<double>(Ui::Steps::ClientX(window, 0) + Ui::Steps::ClientWidth(window));
    const double textLeft = right - static_cast<double>(extent.width) / RatioX(screen) - StateTextInset;
    const double top = HeaderTextTop(window, extent, screen);
    shown.stateText = TextHere(context, Truncate(textLeft), Truncate(top), label);
    // FSTP as float of the checkbox's x before subtracting 1.
    const float boxLeft = F32(textLeft - CheckboxGap);
    shown.stateCheckbox = CheckboxView{.left = Truncate(static_cast<double>(boxLeft) - One),
                                       .top = Truncate(top - One),
                                       .checked = manager.offlineSent == 1};
}
} // namespace

OldText TextOfTheDc(const Ui::OldWindowDrawContext& context, std::int32_t x, std::int32_t y, std::string_view bytes)
{
    return OldText{.text = Core::DecodeWindows1252(bytes),
                   .left = x,
                   .top = y,
                   .font = context.dcFont,
                   .colors = context.textColors};
}

FriendRowView FillTheFriendRow(const Ui::OldWindowDrawContext& context, const Ui::OldList& list,
                               const std::deque<FriendEntry>& friends, std::int32_t row, std::size_t at,
                               const Ui::OldWindowDrawView& view)
{
    const std::size_t size = friends.size();
    FriendRowView shown;
    shown.band = FillTheRowBand(context, list, size, row, view.focusedList);
    const FriendEntry& entry = friends[at];
    const std::int32_t x = list.base.x + FriendNameX;
    const std::int32_t y = Ui::ListRowY(list, size, row);
    // 0x465950 directly, without 0x5542f0's cut for the empty text: empty, it also draws nothing.
    shown.name = TextOfTheDc(context, x, y, entry.name);
    if (list.headers == 1)
        shown.place = TextOfTheDc(context, list.nameWidth + x + PlaceGap, y, PlaceOf(view, entry.state));
    return shown;
}

std::int32_t DrawTheFriendRow(const Ui::OldWindowDrawContext& context, const Ui::OldList& list,
                              const std::deque<FriendEntry>& friends, std::int32_t row, std::size_t at,
                              const Ui::OldWindowDrawView& view)
{
    DrawTheFriendRowView(context.sprites, context.text, FillTheFriendRow(context, list, friends, row, at, view));
    return 1;
}

void DrawTheFriendList(const Ui::OldWindowDrawContext& context, Ui::OldList& list,
                       const std::deque<FriendEntry>& friends, const Ui::OldWindowDrawView& view)
{
    const std::size_t size = friends.size();
    Ui::OldDraw::DrawTheOldList(
        context, list, size,
        Ui::OldDraw::OldListDrawing{.head = [&] { Ui::OldDraw::DrawTheListBar(context.sprites, list, size, view); },
                                    .row = [&](std::int32_t row, std::size_t at)
                                    { return DrawTheFriendRow(context, list, friends, row, at, view); },
                                    .tail = {}});
}

Core::Expected<FriendsWindowView, std::string> FillTheFriendsWindow(Ui::OldWindowManager& manager,
                                                                    Ui::OldWindow& window,
                                                                    const Ui::OldWindowDrawContext& context,
                                                                    const Ui::OldWindowDrawView& view)
{
    if (auto settled = SettleTheFriendsForTheDraw(manager, window, view); !settled.HasValue())
        return Core::Unexpected(std::move(settled).Error());
    const Ui::OldWindowDrawView currentView = Ui::OldDraw::WithCurrentFocus(manager, view);
    FriendsWindowView shown;
    shown.current = window.friends.currentTab;
    if (shown.current == FriendTabNumber)
        shown.tab = FillTheFriendTab(manager, window.tabs[FriendTabNumber], context, currentView);
    else if (shown.current == WindowsTabNumber)
        shown.tab = FillTheWindowsTab(window.tabs[WindowsTabNumber], context, currentView);
    else if (shown.current == LettersTabNumber)
        shown.tab = FillTheLettersTab(manager, window.tabs[LettersTabNumber], context, currentView);
    const std::int32_t width = Ui::Steps::ClientWidth(window);
    shown.bandLeft = ToFloat(Ui::Steps::ClientX(window, 0));
    shown.bandTop = ToFloat(Ui::Steps::ClientY(window, 0));
    shown.bandWidth = ToFloat(width);
    shown.headersLeft = Ui::Steps::ClientX(window, 0);
    shown.headersTop = Ui::Steps::ClientY(window, HeaderY);
    shown.lineLeft = ToFloat(Ui::Steps::ClientX(window, HeaderLineX));
    shown.lineTop = ToFloat(Ui::Steps::ClientY(window, HeaderY) + HeaderLineBelow);
    shown.lineWidth = ToFloat(width - HeaderLineX);
    context.textColors.background = Render::PackedColor{};
    shown.titles = FillTheHeaderTitles(window, context);
    FillTheStateButton(manager, window, context, view, shown);
    return shown;
}

Core::Expected<void, std::string> DrawTheFriendsWindow(Ui::OldWindowManager& manager, Ui::OldWindow& window,
                                                       const Ui::OldWindowDrawContext& context,
                                                       const Ui::OldWindowDrawView& view)
{
    auto shown = FillTheFriendsWindow(manager, window, context, view);
    if (!shown.HasValue())
        return Core::Unexpected(std::move(shown).Error());
    DrawTheFriendsWindowView(context.sprites, context.text, shown.Value());
    return {};
}

Core::Expected<AddFriendBoxView, std::string> FillTheAddFriendBox(Ui::OldWindowManager& manager, Ui::OldWindow& box,
                                                                  const Ui::OldWindowDrawContext& context,
                                                                  const Ui::OldWindowDrawView& view)
{
    if (auto settled = SettleTheFriendsForTheDraw(manager, box, view); !settled.HasValue())
        return Core::Unexpected(std::move(settled).Error());
    const Ui::OldWindowDrawView currentView = Ui::OldDraw::WithCurrentFocus(manager, view);
    AddFriendBoxView shown;
    for (std::size_t at = 0; at < box.add.buttons.size(); ++at)
        shown.buttons[at] = FillTheButton(box.add.buttons[at], context, view);
    Ui::OldEdit& edit = box.add.edit;
    shown.field = FillTheEditField(edit, currentView.focusedEdit != 0 && currentView.focusedEdit == edit.base.id,
                                   context, currentView);
    return shown;
}
} // namespace Client::Ui
