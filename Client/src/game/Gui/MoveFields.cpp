#include "Gui/MoveFields.h"

#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Hud/MoveWindowView.h"

namespace Client::GameGui
{
namespace
{
struct EachMoveRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const MoveRowFields& view, Visit& visit) const
    {
        visit("name", shown.name, view.name);
        visit("level", shown.level, view.level);
        visit("zen", shown.zen, view.zen);
        visit("nameKind", shown.nameKind, view.nameKind);
        visit("levelKind", shown.levelKind, view.levelKind);
        visit("zenKind", shown.zenKind, view.zenKind);
        visit("highlighted", shown.highlighted, view.highlighted);
        visit("y", shown.y, view.y);
        visit("highlightY", shown.highlightY, view.highlightY);
    }
};

// 0x448fa3..0x44906e: the red bar lies 6 above the close row's top, 5 short of the window's width; the close text, 5.
MoveFields FieldsOfTheMove(const Hud::MoveWindowView& view)
{
    constexpr int BarInset = 5;
    constexpr int BarRise = 6;
    constexpr int CloseTextRise = 5;
    MoveFields fields;
    fields.open = view.open;
    if (!view.open)
        return fields;
    fields.width = view.width;
    fields.height = view.height;
    fields.rowHeight = view.rowHeight;
    fields.barWidth = view.width - BarInset;
    fields.closeBarTop = view.closeTop - BarRise;
    fields.closeTextTop = view.closeTop - CloseTextRise;
    fields.nameX = view.nameX;
    fields.levelX = view.levelX;
    fields.zenX = view.zenX;
    fields.middle = view.middle;
    fields.title = view.title;
    fields.nameColumn = view.nameColumn;
    fields.levelColumn = view.levelColumn;
    fields.zenColumn = view.zenColumn;
    fields.close = view.close;
    int y = view.firstRowY;
    for (const Hud::MoveRow& row : view.rows)
    {
        fields.rows.push_back({.name = row.name,
                               .level = row.level,
                               .zen = row.zen,
                               .nameKind = row.nameKind,
                               .levelKind = row.levelKind,
                               .zenKind = row.zenKind,
                               .highlighted = row.highlighted,
                               .y = y,
                               .highlightY = y - 1});
        y += view.rowHeight;
    }
    return fields;
}
} // namespace

template <typename Visit> void MoveModel::EachField(const MoveFields& view, Visit& visit)
{
    MoveFields& shown = m_shown;
    visit("moveOpen", shown.open, view.open);
    visit("moveWidth", shown.width, view.width);
    visit("moveHeight", shown.height, view.height);
    visit("moveRowHeight", shown.rowHeight, view.rowHeight);
    visit("moveBarWidth", shown.barWidth, view.barWidth);
    visit("moveCloseBarTop", shown.closeBarTop, view.closeBarTop);
    visit("moveCloseTextTop", shown.closeTextTop, view.closeTextTop);
    visit("moveNameX", shown.nameX, view.nameX);
    visit("moveLevelX", shown.levelX, view.levelX);
    visit("moveZenX", shown.zenX, view.zenX);
    visit("moveMiddle", shown.middle, view.middle);
    visit("moveTitle", shown.title, view.title);
    visit("moveNameColumn", shown.nameColumn, view.nameColumn);
    visit("moveLevelColumn", shown.levelColumn, view.levelColumn);
    visit("moveZenColumn", shown.zenColumn, view.zenColumn);
    visit("moveClose", shown.close, view.close);
    visit("moveRows", FieldList<MoveRowFields, EachMoveRowField>{.shown = shown.rows, .records = m_rows, .each = {}},
          view.rows);
}

MoveModel::MoveModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, bind);
    m_model.Zone("fila");
    m_model.Zone("cerrar");
}

Gui::GuiModel& MoveModel::Model()
{
    return m_model;
}

void MoveModel::Fill(const Hud::MoveWindowView& view)
{
    FieldFiller fill(m_model);
    EachField(FieldsOfTheMove(view), fill);
}
} // namespace Client::GameGui
