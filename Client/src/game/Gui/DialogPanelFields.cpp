#include "Gui/DialogPanelFields.h"

#include "Guild/GuildDrawing.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiModel.h"
#include "Gui/OldWindowFields.h"
#include "Gui/ViewFields.h"
#include "Ui/DialogView.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
struct EachPanelPieceField
{
    template <typename Piece, typename Visit>
    void operator()(Piece& shown, const PanelPieceFields& view, Visit& visit) const
    {
        visit("art", shown.art, view.art);
        visit("top", shown.top, view.top);
        visit("height", shown.height, view.height);
        visit("uv", shown.uv, view.uv);
    }
};

struct EachPanelRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const PanelRowFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("x", shown.x, view.x);
        visit("y", shown.y, view.y);
        visit("font", shown.font, view.font);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

// 0x6576a0: the edge of 5, the rows of 40, what is left of the height and the edge again.
std::vector<PanelPieceFields> BoxPiecesOf(const Ui::DialogView& view)
{
    constexpr float EdgeHeight = 5.0f;
    constexpr float RowHeight = 40.0f;
    constexpr std::string_view Whole = "0 0 0.83203125 0.625";
    std::vector<PanelPieceFields> pieces;
    auto top = static_cast<float>(view.frameTop);
    const auto add = [&pieces, &top](std::string_view art, float height, std::string uv)
    {
        pieces.push_back({.art = std::string(art), .top = top, .height = height, .uv = std::move(uv)});
        top += height;
    };
    add("borde", EdgeHeight, std::string(Whole));
    for (int row = 0; row < view.frameRows; ++row)
        add("fila", RowHeight, std::string(Whole));
    if (view.frameHeight > 0)
    {
        const Guild::PanelBoxRest rest = Guild::PanelBoxRestOf(view.frameHeight);
        add("fila", rest.height, std::format("0 0 0.83203125 {}", rest.dv));
    }
    add("borde", EdgeHeight, std::string(Whole));
    return pieces;
}

void FillTheButtons(PanelDialogFields& fields, const Ui::DialogView& view)
{
    for (std::size_t at = 0; at < std::min(view.buttons.size(), PanelButtons); ++at)
    {
        const Ui::DialogButtonView& button = view.buttons[at];
        fields.lefts[at] = button.x;
        fields.tops[at] = button.y;
        fields.buttons[at] = {OldButtonFields{.width = static_cast<int>(button.width),
                                              .height = static_cast<int>(button.height),
                                              .label = button.label,
                                              .labelLeft = button.labelRow.x - static_cast<int>(button.x),
                                              .labelTop = button.labelRow.y - static_cast<int>(button.y),
                                              .kind = button.state,
                                              .over = button.mouseOver ? "si" : "no",
                                              .font = button.labelRow.font}};
    }
}

PanelDialogFields FieldsOfThePanels(const Ui::DialogView& view)
{
    // The field's background, Item_Money, from its corner.
    constexpr float BackLeft = 5.0f;
    constexpr float BackTop = 7.0f;
    PanelDialogFields fields;
    fields.open = view.open;
    if (!view.open)
        return fields;
    fields.frame = BoxPiecesOf(view);
    for (const Ui::DialogRowView& row : view.rows)
        fields.rows.push_back({.text = row.text,
                               .x = row.x,
                               .y = row.y,
                               .font = row.font,
                               .color = HexOf(row.color),
                               .background = HexOf(row.background)});
    fields.fieldShown = view.fieldShown;
    fields.fieldX = view.fieldX;
    fields.fieldY = view.fieldY;
    fields.fieldWidth = view.fieldWidth;
    fields.fieldHeight = view.fieldHeight;
    fields.fieldBackLeft = view.fieldX - BackLeft;
    fields.fieldBackTop = view.fieldY - BackTop;
    fields.fieldColor = HexOf(view.fieldColor);
    fields.fieldBackground = HexOf(view.fieldBackground);
    fields.field = FieldsOf(view.field);
    fields.timerShown = view.timerShown;
    fields.timerTop = view.timerY;
    fields.timerWidth = view.timerWidth;
    fields.timerUv = std::format("0 0 {} 1", view.timerDu);
    FillTheButtons(fields, view);
    return fields;
}
} // namespace

template <typename Visit> void PanelDialogModel::EachField(const PanelDialogFields& view, Visit& visit)
{
    PanelDialogFields& shown = m_shown;
    visit("panelsOpen", shown.open, view.open);
    visit("panelsFrame",
          FieldList<PanelPieceFields, EachPanelPieceField>{.shown = shown.frame, .records = m_frame, .each = {}},
          view.frame);
    visit("panelsRows",
          FieldList<PanelRowFields, EachPanelRowField>{.shown = shown.rows, .records = m_rows, .each = {}}, view.rows);
    visit("panelsFieldShown", shown.fieldShown, view.fieldShown);
    visit("panelsFieldX", shown.fieldX, view.fieldX);
    visit("panelsFieldY", shown.fieldY, view.fieldY);
    visit("panelsFieldWidth", shown.fieldWidth, view.fieldWidth);
    visit("panelsFieldHeight", shown.fieldHeight, view.fieldHeight);
    visit("panelsFieldBackLeft", shown.fieldBackLeft, view.fieldBackLeft);
    visit("panelsFieldBackTop", shown.fieldBackTop, view.fieldBackTop);
    visit("panelsFieldColor", shown.fieldColor, view.fieldColor);
    visit("panelsFieldBackground", shown.fieldBackground, view.fieldBackground);
    EachEditField(m_fieldNames, shown.field, view.field, visit);
    visit("panelsTimerShown", shown.timerShown, view.timerShown);
    visit("panelsTimerTop", shown.timerTop, view.timerTop);
    visit("panelsTimerWidth", shown.timerWidth, view.timerWidth);
    visit("panelsTimerUv", shown.timerUv, view.timerUv);
    constexpr std::array<std::array<std::string_view, 3>, PanelButtons> Names{
        {{"panelsButton0", "panelsLeft0", "panelsTop0"}, {"panelsButton1", "panelsLeft1", "panelsTop1"}}};
    for (std::size_t at = 0; at < PanelButtons; ++at)
    {
        visit(Names[at][0], ListOf<OldButtonFields, struct EachButtonField>(shown.buttons[at], m_buttons[at]),
              view.buttons[at]);
        visit(Names[at][1], shown.lefts[at], view.lefts[at]);
        visit(Names[at][2], shown.tops[at], view.tops[at]);
    }
}

PanelDialogModel::PanelDialogModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, bind);
    m_model.Zone("boton");
}

Gui::GuiModel& PanelDialogModel::Model()
{
    return m_model;
}

void PanelDialogModel::Fill(const Ui::DialogView& view)
{
    FieldFiller fill(m_model);
    EachField(FieldsOfThePanels(view), fill);
}
} // namespace Client::GameGui
