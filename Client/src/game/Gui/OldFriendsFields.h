#pragma once

#include "Gui/GuiModel.h"
#include "Gui/OldWindowFields.h"
#include "Gui/ViewFields.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/OldControlViews.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// The fields of the friends window's document (amigos.rml), and of the pieces the other old windows share with it
// (a list's bar, a row's band, a boxed text, a checkbox), as the documents bind them (social Task 8).
namespace Client::GameGui
{
// A field's name from its prefix: `prefix` and the field with a capital, or the field alone when there is no prefix.
[[nodiscard]] std::string FieldName(std::string_view prefix, std::string_view field);

template <typename Text, typename Visit>
void EachText(std::string_view prefix, Text& shown, const OldTextFields& view, Visit& visit)
{
    visit(FieldName(prefix, "Text"), shown.text, view.text);
    visit(FieldName(prefix, "Left"), shown.left, view.left);
    visit(FieldName(prefix, "Top"), shown.top, view.top);
    visit(FieldName(prefix, "Font"), shown.font, view.font);
    visit(FieldName(prefix, "Color"), shown.color, view.color);
    visit(FieldName(prefix, "Background"), shown.background, view.background);
}

// A text in a box of columns (0x467060's modes 2 and 5): `columns` is "<first> <width>", and a text that is not drawn
// has no `drawn`.
struct OldBoxedFields
{
    OldTextFields text;
    bool drawn = false;
    std::string columns;

    friend bool operator==(const OldBoxedFields&, const OldBoxedFields&) = default;
};

template <typename Boxed, typename Visit>
void EachBoxed(std::string_view prefix, Boxed& shown, const OldBoxedFields& view, Visit& visit)
{
    EachText(prefix, shown.text, view.text, visit);
    visit(FieldName(prefix, "Drawn"), shown.drawn, view.drawn);
    visit(FieldName(prefix, "Columns"), shown.columns, view.columns);
}

// A row's chosen band (0x461cd0): its kind (`elegida`, `elegida-con-teclas`; empty, none) and where it goes.
struct OldBandFields
{
    std::string kind;
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;

    friend bool operator==(const OldBandFields&, const OldBandFields&) = default;
};

template <typename Band, typename Visit> void EachBand(Band& shown, const OldBandFields& view, Visit& visit)
{
    visit("bandKind", shown.kind, view.kind);
    visit("bandLeft", shown.left, view.left);
    visit("bandTop", shown.top, view.top);
    visit("bandWidth", shown.width, view.width);
}

// A checkbox (0x463090): its corner and whether it is checked.
struct OldCheckFields
{
    int left = 0;
    int top = 0;
    bool checked = false;

    friend bool operator==(const OldCheckFields&, const OldCheckFields&) = default;
};

template <typename Check, typename Visit>
void EachCheck(std::string_view prefix, Check& shown, const OldCheckFields& view, Visit& visit)
{
    visit(FieldName(prefix, "Left"), shown.left, view.left);
    visit(FieldName(prefix, "Top"), shown.top, view.top);
    visit(FieldName(prefix, "Checked"), shown.checked, view.checked);
}

// A list's bar as the template `s1-barra-vieja` reads it (0x461890): the exact places the game worked out, and the
// blends of its pieces (`mode` the arrows', `edgeMode` the track's and `thumbMode` the thumb's) as the batch was when
// it drew.
struct OldBarFields
{
    float arrowX = 0.0f;
    float upY = 0.0f;
    float downY = 0.0f;
    bool upPressed = false;
    bool downPressed = false;
    float trackX1 = 0.0f;
    float trackX2 = 0.0f;
    float trackTop = 0.0f;
    float track = 0.0f;
    float thumbX = 0.0f;
    float thumbWidth = 0.0f;
    float thumbTop = 0.0f;
    float thumbHeight = 0.0f;
    float tipY = 0.0f;
    std::string mode{"alpha"};
    std::string edgeMode{"alpha"};
    std::string thumbMode{"alpha"};

    friend bool operator==(const OldBarFields&, const OldBarFields&) = default;
};

struct EachBarField
{
    template <typename Bar, typename Visit> void operator()(Bar& shown, const OldBarFields& view, Visit& visit) const
    {
        visit("arrowX", shown.arrowX, view.arrowX);
        visit("upY", shown.upY, view.upY);
        visit("downY", shown.downY, view.downY);
        visit("upPressed", shown.upPressed, view.upPressed);
        visit("downPressed", shown.downPressed, view.downPressed);
        visit("trackX1", shown.trackX1, view.trackX1);
        visit("trackX2", shown.trackX2, view.trackX2);
        visit("trackTop", shown.trackTop, view.trackTop);
        visit("track", shown.track, view.track);
        visit("thumbX", shown.thumbX, view.thumbX);
        visit("thumbWidth", shown.thumbWidth, view.thumbWidth);
        visit("thumbTop", shown.thumbTop, view.thumbTop);
        visit("thumbHeight", shown.thumbHeight, view.thumbHeight);
        visit("tipY", shown.tipY, view.tipY);
        visit("mode", shown.mode, view.mode);
        visit("edgeMode", shown.edgeMode, view.edgeMode);
        visit("thumbMode", shown.thumbMode, view.thumbMode);
    }
};

// 0x460970's row (a friend, a chat's member): the band, the name and the place.
struct OldFriendRowFields
{
    OldBandFields band;
    OldTextFields name;
    OldTextFields place;

    friend bool operator==(const OldFriendRowFields&, const OldFriendRowFields&) = default;
};

struct EachFriendRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const OldFriendRowFields& view, Visit& visit) const
    {
        EachBand(shown.band, view.band, visit);
        EachText("name", shown.name, view.name, visit);
        EachText("place", shown.place, view.place, visit);
    }
};

// 0x462a60's row: the band and the window's title.
struct OldWindowRowFields
{
    OldBandFields band;
    OldTextFields title;

    friend bool operator==(const OldWindowRowFields&, const OldWindowRowFields&) = default;
};

struct EachWindowRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const OldWindowRowFields& view, Visit& visit) const
    {
        EachBand(shown.band, view.band, visit);
        EachText("title", shown.title, view.title, visit);
    }
};

// 0x4641f0's row: the checkbox, the envelope (`leida` or `nueva`), the sender, the date and the subject.
struct OldLetterRowFields
{
    OldBandFields band;
    OldCheckFields check;
    int mailLeft = 0;
    int mailTop = 0;
    std::string mailKind;
    OldBoxedFields sender;
    OldBoxedFields date;
    OldBoxedFields subject;

    friend bool operator==(const OldLetterRowFields&, const OldLetterRowFields&) = default;
};

struct EachLetterRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const OldLetterRowFields& view, Visit& visit) const
    {
        EachBand(shown.band, view.band, visit);
        EachCheck("check", shown.check, view.check, visit);
        visit("mailLeft", shown.mailLeft, view.mailLeft);
        visit("mailTop", shown.mailTop, view.mailTop);
        visit("mailKind", shown.mailKind, view.mailKind);
        EachBoxed("sender", shown.sender, view.sender, visit);
        EachBoxed("date", shown.date, view.date, visit);
        EachBoxed("subject", shown.subject, view.subject, visit);
    }
};

// The line between two columns.
struct OldMarkFields
{
    float left = 0.0f;

    friend bool operator==(const OldMarkFields&, const OldMarkFields&) = default;
};

struct EachMarkField
{
    template <typename Mark, typename Visit> void operator()(Mark& shown, const OldMarkFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
    }
};

// A piece of 0x4a2460's tab headers: `borde`, `actual` or `otra`.
struct OldHeaderPieceFields
{
    std::string kind;
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    friend bool operator==(const OldHeaderPieceFields&, const OldHeaderPieceFields&) = default;
};

struct EachHeaderPieceField
{
    template <typename Piece, typename Visit>
    void operator()(Piece& shown, const OldHeaderPieceFields& view, Visit& visit) const
    {
        visit("kind", shown.kind, view.kind);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
    }
};

// A button of a window and where it stands: the document puts the template at the corner.
struct OldPlacedButtonFields
{
    int left = 0;
    int top = 0;
    std::vector<OldButtonFields> button;
};

inline constexpr std::size_t MaxTabButtons = 5;

struct OldFriendsFields
{
    // 1 friends, 2 windows, 3 letters; 0, the window has no tab.
    int tab = 0;
    // The black under the list and the columns' band with its lines (0x49cc20 and 0x49e7f0).
    float bottomLeft = 0.0f;
    float bottomTop = 0.0f;
    float bottomWidth = 0.0f;
    float bottomHeight = 0.0f;
    float barLeft = 0.0f;
    float barWidth = 0.0f;
    float barLineTop = 0.0f;
    float barTop = 0.0f;
    float barLowerLineTop = 0.0f;
    float marksTop = 0.0f;
    float marksHeight = 0.0f;
    float marksTickTop = 0.0f;
    std::vector<OldBarFields> listBar;
    std::vector<OldFriendRowFields> friendRows;
    std::vector<OldWindowRowFields> windowRows;
    std::vector<OldLetterRowFields> letterRows;
    std::vector<OldMarkFields> marks;
    std::array<OldTextFields, 3> tabTitles;
    OldCheckFields allCheck;
    int allMailLeft = 0;
    int allMailTop = 0;
    int tabButtonCount = 0;
    std::array<int, MaxTabButtons> tabButtonLefts{};
    std::array<int, MaxTabButtons> tabButtonTops{};
    std::array<std::vector<OldButtonFields>, MaxTabButtons> tabButtons;
    // The headers' black band, the three headers, the line under them, their titles and the state.
    float bandLeft = 0.0f;
    float bandTop = 0.0f;
    float bandWidth = 0.0f;
    std::vector<OldHeaderPieceFields> headerPieces;
    float lineLeft = 0.0f;
    float lineTop = 0.0f;
    float lineWidth = 0.0f;
    std::array<OldTextFields, 3> headerTitles;
    OldTextFields stateText;
    OldCheckFields stateCheck;
};

// The records of the friends window's lists.
struct OldFriendsLists
{
    std::vector<Gui::GuiRecord> listBar;
    std::vector<Gui::GuiRecord> friendRows;
    std::vector<Gui::GuiRecord> windowRows;
    std::vector<Gui::GuiRecord> letterRows;
    std::vector<Gui::GuiRecord> marks;
    std::vector<Gui::GuiRecord> headerPieces;
    std::array<std::vector<Gui::GuiRecord>, MaxTabButtons> tabButtons;
};

template <typename Visit>
void EachFriendsField(OldFriendsFields& shown, const OldFriendsFields& view, OldFriendsLists& lists, Visit& visit)
{
    static const std::array<std::string, 3> TabTitleNames{"tabTitle0", "tabTitle1", "tabTitle2"};
    static const std::array<std::string, 3> HeaderTitleNames{"headerTitle0", "headerTitle1", "headerTitle2"};
    static const std::array<std::string, MaxTabButtons> LeftNames = ArrayFieldNames<MaxTabButtons>("tabButtonLeft");
    static const std::array<std::string, MaxTabButtons> TopNames = ArrayFieldNames<MaxTabButtons>("tabButtonTop");
    static const std::array<std::string, MaxTabButtons> ButtonNames = ArrayFieldNames<MaxTabButtons>("tabButton");
    visit("tab", shown.tab, view.tab);
    visit("bottomLeft", shown.bottomLeft, view.bottomLeft);
    visit("bottomTop", shown.bottomTop, view.bottomTop);
    visit("bottomWidth", shown.bottomWidth, view.bottomWidth);
    visit("bottomHeight", shown.bottomHeight, view.bottomHeight);
    visit("barLeft", shown.barLeft, view.barLeft);
    visit("barWidth", shown.barWidth, view.barWidth);
    visit("barLineTop", shown.barLineTop, view.barLineTop);
    visit("barTop", shown.barTop, view.barTop);
    visit("barLowerLineTop", shown.barLowerLineTop, view.barLowerLineTop);
    visit("marksTop", shown.marksTop, view.marksTop);
    visit("marksHeight", shown.marksHeight, view.marksHeight);
    visit("marksTickTop", shown.marksTickTop, view.marksTickTop);
    visit("listBar", ListOf<OldBarFields, EachBarField>(shown.listBar, lists.listBar), view.listBar);
    visit("friendRows", ListOf<OldFriendRowFields, EachFriendRowField>(shown.friendRows, lists.friendRows),
          view.friendRows);
    visit("windowRows", ListOf<OldWindowRowFields, EachWindowRowField>(shown.windowRows, lists.windowRows),
          view.windowRows);
    visit("letterRows", ListOf<OldLetterRowFields, EachLetterRowField>(shown.letterRows, lists.letterRows),
          view.letterRows);
    visit("marks", ListOf<OldMarkFields, EachMarkField>(shown.marks, lists.marks), view.marks);
    for (std::size_t at = 0; at < shown.tabTitles.size(); ++at)
        EachText(TabTitleNames[at], shown.tabTitles[at], view.tabTitles[at], visit);
    EachCheck("allCheck", shown.allCheck, view.allCheck, visit);
    visit("allMailLeft", shown.allMailLeft, view.allMailLeft);
    visit("allMailTop", shown.allMailTop, view.allMailTop);
    visit("tabButtonCount", shown.tabButtonCount, view.tabButtonCount);
    for (std::size_t at = 0; at < MaxTabButtons; ++at)
    {
        visit(LeftNames[at], shown.tabButtonLefts[at], view.tabButtonLefts[at]);
        visit(TopNames[at], shown.tabButtonTops[at], view.tabButtonTops[at]);
        visit(ButtonNames[at], ListOf<OldButtonFields, EachButtonField>(shown.tabButtons[at], lists.tabButtons[at]),
              view.tabButtons[at]);
    }
    visit("bandLeft", shown.bandLeft, view.bandLeft);
    visit("bandTop", shown.bandTop, view.bandTop);
    visit("bandWidth", shown.bandWidth, view.bandWidth);
    visit("headerPieces", ListOf<OldHeaderPieceFields, EachHeaderPieceField>(shown.headerPieces, lists.headerPieces),
          view.headerPieces);
    visit("lineLeft", shown.lineLeft, view.lineLeft);
    visit("lineTop", shown.lineTop, view.lineTop);
    visit("lineWidth", shown.lineWidth, view.lineWidth);
    for (std::size_t at = 0; at < shown.headerTitles.size(); ++at)
        EachText(HeaderTitleNames[at], shown.headerTitles[at], view.headerTitles[at], visit);
    EachText("state", shown.stateText, view.stateText, visit);
    EachCheck("stateCheck", shown.stateCheck, view.stateCheck, visit);
}

// The friends window's fields from its view.
[[nodiscard]] OldFriendsFields FriendsFieldsOf(const Ui::FriendsWindowView& view);
// A list's bar from its frame, with the blends its pieces are drawn in.
[[nodiscard]] OldBarFields BarFieldsOf(const Ui::OldListFrame& frame, std::string_view mode, std::string_view edgeMode);
[[nodiscard]] OldBoxedFields BoxedFieldsOf(const Ui::OldBoxedText& boxed);
[[nodiscard]] OldBandFields BandFieldsOf(const Ui::OldRowBand& band);
[[nodiscard]] OldFriendRowFields FriendRowFieldsOf(const Ui::FriendRowView& row);
} // namespace Client::GameGui
