#pragma once

#include "Gui/GuiModel.h"
#include "Gui/OldFriendsFields.h"
#include "Gui/OldWindowFields.h"
#include "Gui/ViewFields.h"
#include "Ui/LetterWindowViews.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// The fields of the letters' documents (carta-leer.rml and carta-escribir.rml): the body's lines and bar, the black of
// the header and of the buttons' row, the labels, the three EDITs and the buttons (social Task 8).
namespace Client::GameGui
{
inline constexpr std::size_t MaxLetterButtons = 5;

// The buttons of a window, each at its corner; the document puts the template `s1-boton` at each.
struct OldButtonRowFields
{
    int count = 0;
    std::array<int, MaxLetterButtons> lefts{};
    std::array<int, MaxLetterButtons> tops{};
    std::array<std::vector<OldButtonFields>, MaxLetterButtons> buttons;
};

struct OldButtonRowLists
{
    std::array<std::vector<Gui::GuiRecord>, MaxLetterButtons> buttons;
};

// `<prefix>Count`, and for each button `<prefix>Left<n>`, `<prefix>Top<n>` and the list `<prefix><n>`.
template <typename Visit>
void EachButtonRow(std::string_view prefix, OldButtonRowFields& shown, const OldButtonRowFields& view,
                   OldButtonRowLists& lists, Visit& visit)
{
    visit(std::string(prefix) + "Count", shown.count, view.count);
    for (std::size_t at = 0; at < MaxLetterButtons; ++at)
    {
        const std::string number = std::to_string(at);
        visit(std::string(prefix) + "Left" + number, shown.lefts[at], view.lefts[at]);
        visit(std::string(prefix) + "Top" + number, shown.tops[at], view.tops[at]);
        visit(std::string(prefix) + number,
              ListOf<OldButtonFields, EachButtonField>(shown.buttons[at], lists.buttons[at]), view.buttons[at]);
    }
}

// A line of the letter's body (0x465770).
struct OldBodyLineFields
{
    OldTextFields line;

    friend bool operator==(const OldBodyLineFields&, const OldBodyLineFields&) = default;
};

struct EachBodyLineField
{
    template <typename Line, typename Visit>
    void operator()(Line& shown, const OldBodyLineFields& view, Visit& visit) const
    {
        EachText("", shown.line, view.line, visit);
    }
};

// The letter's body, read (0x499d60).
struct OldReadFields
{
    std::vector<OldBarFields> bodyBar;
    std::vector<OldBodyLineFields> body;
    float left = 0.0f;
    float width = 0.0f;
    float buttonsWidth = 0.0f;
    float buttonsLineTop = 0.0f;
    float buttonsBarTop = 0.0f;
    bool portraitSide = false;
    float portraitLineLeft = 0.0f;
    float headerLineTop = 0.0f;
    float headerTop = 0.0f;
    // The blend of the rectangles and the header's text: the batch as the body's rows left it.
    std::string mode{"alpha-notest"};
    OldTextFields header;
    OldButtonRowFields buttons;
};

struct OldReadLists
{
    std::vector<Gui::GuiRecord> bodyBar;
    std::vector<Gui::GuiRecord> body;
    OldButtonRowLists buttons;
};

template <typename Visit>
void EachReadField(OldReadFields& shown, const OldReadFields& view, OldReadLists& lists, Visit& visit)
{
    visit("readBodyBar", ListOf<OldBarFields, EachBarField>(shown.bodyBar, lists.bodyBar), view.bodyBar);
    visit("readBody", ListOf<OldBodyLineFields, EachBodyLineField>(shown.body, lists.body), view.body);
    visit("readLeft", shown.left, view.left);
    visit("readWidth", shown.width, view.width);
    visit("readButtonsWidth", shown.buttonsWidth, view.buttonsWidth);
    visit("readButtonsLineTop", shown.buttonsLineTop, view.buttonsLineTop);
    visit("readButtonsBarTop", shown.buttonsBarTop, view.buttonsBarTop);
    visit("readPortraitSide", shown.portraitSide, view.portraitSide);
    visit("readPortraitLineLeft", shown.portraitLineLeft, view.portraitLineLeft);
    visit("readHeaderLineTop", shown.headerLineTop, view.headerLineTop);
    visit("readHeaderBarTop", shown.headerTop, view.headerTop);
    visit("readMode", shown.mode, view.mode);
    EachText("readHeader", shown.header, view.header, visit);
    EachButtonRow("readButton", shown.buttons, view.buttons, lists.buttons, visit);
}

// The letter being written (0x498480).
struct OldWriteFields
{
    float left = 0.0f;
    float width = 0.0f;
    float headerTop = 0.0f;
    float headerLine1Top = 0.0f;
    float headerLine2Top = 0.0f;
    float bottomTop = 0.0f;
    OldBoxedFields toLabel;
    OldBoxedFields subjectLabel;
    OldEditFields to;
    OldEditFields subject;
    OldEditFields body;
    std::vector<OldBarFields> bodyBar;
    // The blends the label and the EDITs are drawn in.
    std::string mode{"alpha-notest"};
    OldButtonRowFields buttons;
};

struct OldWriteLists
{
    std::vector<Gui::GuiRecord> bodyBar;
    OldButtonRowLists buttons;
};

template <typename Visit>
void EachWriteField(OldWriteFields& shown, const OldWriteFields& view, OldWriteLists& lists, Visit& visit)
{
    visit("writeLeft", shown.left, view.left);
    visit("writeWidth", shown.width, view.width);
    visit("writeHeaderTop", shown.headerTop, view.headerTop);
    visit("writeHeaderLine1Top", shown.headerLine1Top, view.headerLine1Top);
    visit("writeHeaderLine2Top", shown.headerLine2Top, view.headerLine2Top);
    visit("writeBottomTop", shown.bottomTop, view.bottomTop);
    EachBoxed("writeToLabel", shown.toLabel, view.toLabel, visit);
    EachBoxed("writeSubjectLabel", shown.subjectLabel, view.subjectLabel, visit);
    EachEditField("writeTo", shown.to, view.to, visit);
    EachEditField("writeSubject", shown.subject, view.subject, visit);
    EachEditField("writeBody", shown.body, view.body, visit);
    visit("writeBodyBar", ListOf<OldBarFields, EachBarField>(shown.bodyBar, lists.bodyBar), view.bodyBar);
    visit("writeMode", shown.mode, view.mode);
    EachButtonRow("writeButton", shown.buttons, view.buttons, lists.buttons, visit);
}

[[nodiscard]] OldReadFields ReadFieldsOf(const Ui::LetterReadView& view);
[[nodiscard]] OldWriteFields WriteFieldsOf(const Ui::LetterWriteView& view);
} // namespace Client::GameGui
