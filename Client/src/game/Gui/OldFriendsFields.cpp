#include "Gui/OldFriendsFields.h"

#include "Gui/OldWindowFields.h"
#include "Math/X87.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/OldControlViews.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Math::F32;

// 0x461890: the arrows are 12 from the right edge and the bottom, and the top one a point above the list.
constexpr double ArrowInset = 12.0;
// 0x4a2620: the headers are 0x35 x 0x13.
constexpr std::int32_t HeaderWidth = 0x35;
constexpr std::int32_t HeaderHeight = 0x13;
// The draw's float 1, 2 and 3.
constexpr double One = 1.0;
constexpr double Two = 2.0;
constexpr double Three = 3.0;
constexpr const char* Border = "borde";

OldHeaderPieceFields Piece(const char* kind, float left, float top, float width, float height)
{
    return OldHeaderPieceFields{.kind = kind, .left = left, .top = top, .width = width, .height = height};
}

// 0x4a2460: `count` headers side by side from (x, y), as the draw's x87 sums leave them.
std::vector<OldHeaderPieceFields> HeaderPiecesOf(std::int32_t x, std::int32_t y, std::int32_t count,
                                                 std::int32_t current)
{
    std::vector<OldHeaderPieceFields> pieces;
    std::int32_t left = x;
    for (std::int32_t at = 0; at < count; ++at, left += HeaderWidth)
    {
        const double fx = static_cast<float>(left);
        const double fy = static_cast<float>(y);
        const double fw = static_cast<float>(HeaderWidth);
        const double fh = static_cast<float>(HeaderHeight);
        if (at == current)
        {
            pieces.push_back(Piece(Border, F32(fx), F32(fy), F32(fw), 1.0f));
            pieces.push_back(Piece(Border, F32(fx - One), F32(fy), 1.0f, F32(fh)));
            pieces.push_back(Piece(Border, F32(fw + fx - One), F32(fy), 1.0f, F32(fh)));
            pieces.push_back(Piece("actual", F32(fx), F32(fy + One), F32(fw - One), F32(fh - One)));
            continue;
        }
        const float below = F32(fy + One);
        pieces.push_back(Piece(Border, F32(fx), below, F32(fw), 1.0f));
        pieces.push_back(Piece(Border, F32(fw + fx - One), below, 1.0f, F32(fh - One)));
        pieces.push_back(Piece(Border, F32(fx), F32(fh + fy - One), F32(fw), 1.0f));
        pieces.push_back(Piece("otra", F32(fx), F32(fy + Two), F32(fw - One), F32(fh - Three)));
    }
    return pieces;
}

OldCheckFields CheckFieldsOf(const Ui::CheckboxView& checkbox)
{
    return OldCheckFields{.left = checkbox.left, .top = checkbox.top, .checked = checkbox.checked};
}

OldFriendRowFields FriendRowFieldsOf(const Ui::FriendRowView& row)
{
    return OldFriendRowFields{
        .band = BandFieldsOf(row.band), .name = TextFieldsOf(row.name), .place = TextFieldsOf(row.place)};
}

OldLetterRowFields LetterRowFieldsOf(const Ui::LetterRowView& row)
{
    OldLetterRowFields fields;
    fields.band = BandFieldsOf(row.band);
    fields.check = OldCheckFields{.left = row.checkboxLeft, .top = row.checkboxTop, .checked = row.selected};
    fields.mailLeft = row.mailLeft;
    fields.mailTop = row.mailTop;
    fields.mailKind = row.read ? "leida" : "nueva";
    fields.sender = BoxedFieldsOf(row.sender);
    fields.date = BoxedFieldsOf(row.date);
    fields.subject = BoxedFieldsOf(row.subject);
    return fields;
}

void FillTheChrome(OldFriendsFields& fields, const Ui::TabChromeView& chrome)
{
    fields.bottomLeft = chrome.bottomLeft;
    fields.bottomTop = chrome.bottomTop;
    fields.bottomWidth = chrome.bottomWidth;
    fields.bottomHeight = chrome.bottomHeight;
    fields.barLeft = chrome.barLeft;
    fields.barWidth = chrome.barWidth;
    fields.barLineTop = chrome.barLineTop;
    fields.barTop = chrome.barTop;
    fields.barLowerLineTop = chrome.barLowerLineTop;
}

void FillTheMarks(OldFriendsFields& fields, const Ui::ColumnMarksView& marks)
{
    fields.marksTop = marks.separatorTop;
    fields.marksHeight = marks.separatorHeight;
    fields.marksTickTop = marks.tickTop;
    for (const float left : marks.separatorLefts)
        fields.marks.push_back(OldMarkFields{.left = left});
}

void FillTheButtons(OldFriendsFields& fields, const std::vector<Ui::OldButtonView>& buttons)
{
    fields.tabButtonCount = static_cast<int>(buttons.size());
    for (std::size_t at = 0; at < buttons.size() && at < MaxTabButtons; ++at)
    {
        fields.tabButtonLefts[at] = buttons[at].left;
        fields.tabButtonTops[at] = buttons[at].top;
        fields.tabButtons[at] = {ButtonFieldsOf(buttons[at])};
    }
}

void FillTheFriendsTab(OldFriendsFields& fields, const Ui::FriendsTabView& tab)
{
    fields.tab = 1;
    FillTheChrome(fields, tab.chrome);
    fields.listBar = {BarFieldsOf(tab.frame, "opaque", "opaque")};
    for (const Ui::FriendRowView& row : tab.rows)
        fields.friendRows.push_back(FriendRowFieldsOf(row));
    FillTheButtons(fields, tab.buttons);
    FillTheMarks(fields, tab.marks);
    for (std::size_t at = 0; at < tab.titles.size(); ++at)
        fields.tabTitles[at] = TextFieldsOf(tab.titles[at]);
}

void FillTheWindowsTab(OldFriendsFields& fields, const Ui::WindowsTabView& tab)
{
    fields.tab = 2;
    FillTheChrome(fields, tab.chrome);
    fields.listBar = {BarFieldsOf(tab.frame, "alpha-notest", "alpha-notest")};
    for (const Ui::WindowRowView& row : tab.rows)
        fields.windowRows.push_back(
            OldWindowRowFields{.band = BandFieldsOf(row.band), .title = TextFieldsOf(row.title)});
    FillTheButtons(fields, tab.buttons);
    fields.tabTitles[0] = TextFieldsOf(tab.title);
}

void FillTheLettersTab(OldFriendsFields& fields, const Ui::LettersTabView& tab)
{
    fields.tab = 3;
    FillTheChrome(fields, tab.chrome);
    fields.listBar = {BarFieldsOf(tab.frame, "opaque", "opaque")};
    for (const Ui::LetterRowView& row : tab.rows)
        fields.letterRows.push_back(LetterRowFieldsOf(row));
    FillTheButtons(fields, tab.buttons);
    FillTheMarks(fields, tab.marks);
    fields.allCheck = OldCheckFields{.left = tab.allCheckboxLeft, .top = tab.allCheckboxTop, .checked = tab.allChecked};
    fields.allMailLeft = tab.mailLeft;
    fields.allMailTop = tab.mailTop;
    for (std::size_t at = 0; at < tab.titles.size(); ++at)
        fields.tabTitles[at] = TextFieldsOf(tab.titles[at]);
}
} // namespace

OldBarFields BarFieldsOf(const Ui::OldListFrame& frame, std::string_view mode, std::string_view edgeMode)
{
    const double right = static_cast<double>(static_cast<float>(frame.left)) + static_cast<double>(frame.width);
    const std::int32_t bottom = frame.top + frame.height;
    OldBarFields bar;
    bar.arrowX = F32(right - ArrowInset);
    bar.upY = F32(static_cast<double>(frame.top) - One);
    bar.downY = F32(static_cast<double>(bottom) - ArrowInset);
    bar.upPressed = frame.upPressed;
    bar.downPressed = frame.downPressed;
    bar.trackX1 = F32(right - static_cast<double>(frame.thumbWidth) + One);
    bar.trackX2 = F32(right);
    bar.trackTop = frame.trackTop;
    bar.track = F32(static_cast<double>(frame.trackBottom) - static_cast<double>(frame.trackTop));
    bar.thumbX = F32(right - static_cast<double>(frame.thumbWidth) + Two);
    bar.thumbWidth = F32(static_cast<double>(frame.thumbWidth) - Two);
    bar.thumbTop = frame.thumbTop;
    bar.thumbHeight = frame.thumbHeight;
    bar.tipY = F32(static_cast<double>(frame.placedThumbHeight) + static_cast<double>(frame.thumbTop) - One);
    bar.mode = std::string(mode);
    bar.edgeMode = std::string(edgeMode);
    bar.thumbMode = std::string(edgeMode);
    return bar;
}

OldBoxedFields BoxedFieldsOf(const Ui::OldBoxedText& boxed)
{
    OldBoxedFields fields;
    fields.text = TextFieldsOf(boxed.text);
    fields.drawn = boxed.drawn;
    fields.columns = std::format("{} {}", boxed.firstColumn, boxed.width);
    return fields;
}

OldBandFields BandFieldsOf(const Ui::OldRowBand& band)
{
    return OldBandFields{.kind = band.kind, .left = band.left, .top = band.top, .width = band.width};
}

std::string FieldName(std::string_view prefix, std::string_view field)
{
    std::string name(prefix);
    name += field;
    if (prefix.empty() && !name.empty())
        name[0] = static_cast<char>(name[0] - 'A' + 'a');
    return name;
}

OldFriendsFields FriendsFieldsOf(const Ui::FriendsWindowView& view)
{
    OldFriendsFields fields;
    if (const auto* tab = std::get_if<Ui::FriendsTabView>(&view.tab))
        FillTheFriendsTab(fields, *tab);
    else if (const auto* windows = std::get_if<Ui::WindowsTabView>(&view.tab))
        FillTheWindowsTab(fields, *windows);
    else if (const auto* letters = std::get_if<Ui::LettersTabView>(&view.tab))
        FillTheLettersTab(fields, *letters);
    fields.bandLeft = view.bandLeft;
    fields.bandTop = view.bandTop;
    fields.bandWidth = view.bandWidth;
    fields.headerPieces =
        HeaderPiecesOf(view.headersLeft, view.headersTop, static_cast<std::int32_t>(view.titles.size()), view.current);
    fields.lineLeft = view.lineLeft;
    fields.lineTop = view.lineTop;
    fields.lineWidth = view.lineWidth;
    for (std::size_t at = 0; at < view.titles.size(); ++at)
        fields.headerTitles[at] = TextFieldsOf(view.titles[at]);
    fields.stateText = TextFieldsOf(view.stateText);
    fields.stateCheck = CheckFieldsOf(view.stateCheckbox);
    return fields;
}
} // namespace Client::GameGui
