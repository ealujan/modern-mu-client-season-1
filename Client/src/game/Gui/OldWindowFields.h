#pragma once

#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/PackedColor.h"
#include "Ui/OldControlViews.h"

#include <format>
#include <string>
#include <string_view>
#include <vector>

// What the old windows' documents read (social Task 8): the fields of a text, a button and an EDIT as the documents
// bind them, with their visitors (see ViewFields.h), and the views' conversions to them.
namespace Client::GameGui
{
// A text as the game puts it out: where, in which font and with which colors, as a document reads them.
struct OldTextFields
{
    std::string text;
    int left = 0;
    int top = 0;
    std::string font{"normal"};
    std::string color{"ffffffff"};
    std::string background{"00000000"};

    friend bool operator==(const OldTextFields&, const OldTextFields&) = default;
};

// The old button as the template `s1-boton` reads it: its size, its label's place from its corner, its look as words.
struct OldButtonFields
{
    int width = 0;
    int height = 0;
    std::string label;
    int labelLeft = 0;
    int labelTop = 0;
    std::string kind;
    std::string over;
    std::string font{"normal"};

    friend bool operator==(const OldButtonFields&, const OldButtonFields&) = default;
};

// An EDIT as `mu-edit` reads it, with the box the game gave it.
struct OldEditFields
{
    bool shown = false;
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    std::string text;
    bool masked = false;
    bool multiline = false;
    int firstColumn = 0;
    int caretRow = 0;
    int caretColumn = -1;
    int selectionStart = 0;
    int selectionEnd = 0;
    bool blackUnder = false;
    int rowHeight = 0;
    int visibleLines = 0;
    int lineCount = 0;
};

struct EachTextField
{
    template <typename Text, typename Visit> void operator()(Text& shown, const OldTextFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("font", shown.font, view.font);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

struct EachButtonField
{
    template <typename Button, typename Visit>
    void operator()(Button& shown, const OldButtonFields& view, Visit& visit) const
    {
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
        visit("label", shown.label, view.label);
        visit("labelLeft", shown.labelLeft, view.labelLeft);
        visit("labelTop", shown.labelTop, view.labelTop);
        visit("kind", shown.kind, view.kind);
        visit("over", shown.over, view.over);
        visit("font", shown.font, view.font);
    }
};

template <typename Item, typename Each>
FieldList<Item, Each> ListOf(std::vector<Item>& shown, std::vector<Gui::GuiRecord>& records)
{
    return FieldList<Item, Each>{.shown = shown, .records = records, .each = {}};
}

template <typename Visit>
void EachEditField(std::string_view name, OldEditFields& shown, const OldEditFields& view, Visit& visit)
{
    const auto named = [name](std::string_view field) { return std::format("{}{}", name, field); };
    visit(named("Shown"), shown.shown, view.shown);
    visit(named("Left"), shown.left, view.left);
    visit(named("Top"), shown.top, view.top);
    visit(named("Width"), shown.width, view.width);
    visit(named("Height"), shown.height, view.height);
    visit(named("Text"), shown.text, view.text);
    visit(named("Masked"), shown.masked, view.masked);
    visit(named("Multiline"), shown.multiline, view.multiline);
    visit(named("FirstColumn"), shown.firstColumn, view.firstColumn);
    visit(named("CaretRow"), shown.caretRow, view.caretRow);
    visit(named("CaretColumn"), shown.caretColumn, view.caretColumn);
    visit(named("SelectionStart"), shown.selectionStart, view.selectionStart);
    visit(named("SelectionEnd"), shown.selectionEnd, view.selectionEnd);
    visit(named("BlackUnder"), shown.blackUnder, view.blackUnder);
    visit(named("RowHeight"), shown.rowHeight, view.rowHeight);
    visit(named("VisibleLines"), shown.visibleLines, view.visibleLines);
    visit(named("LineCount"), shown.lineCount, view.lineCount);
}

// A color as the eight hex digits the documents read: 0xAABBGGRR.
[[nodiscard]] std::string HexOf(Render::PackedColor color);
[[nodiscard]] OldTextFields TextFieldsOf(const Ui::OldText& text);
[[nodiscard]] OldButtonFields ButtonFieldsOf(const Ui::OldButtonView& button);
[[nodiscard]] OldEditFields EditFieldsOf(const Ui::EditFieldView& field);
} // namespace Client::GameGui
