#include "Gui/GridNumbersWindows.h"

#include "Core/Expected.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/ViewFields.h"
#include "Hud/GridNumbersView.h"
#include "Render/CanvasTransform.h"

#include <memory>
#include <string>

namespace Client::GameGui
{
namespace
{
// A number over an item as `item.<name>` in data-for.
struct EachGridNumberField
{
    template <typename Number, typename Visit>
    void operator()(Number& shown, const Hud::GridNumber& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("value", shown.value, view.value);
        visit("bundle", shown.bundle, view.bundle);
    }
};

using GridNumberRecords = FieldList<Hud::GridNumber, EachGridNumberField>;
} // namespace

GridNumbersModel::GridNumbersModel() : FieldsModel(GridNumbersModelName)
{
    FieldBinder bind(m_model);
    const GridNumberRecords numbers{.shown = m_shown, .records = m_numbers, .each = {}};
    bind("numbers", numbers, m_shown);
}

void GridNumbersModel::Fill(const Hud::GridNumbersView& view)
{
    FieldFiller fill(m_model);
    const GridNumberRecords numbers{.shown = m_shown, .records = m_numbers, .each = {}};
    fill("numbers", numbers, view.numbers);
}

Core::Expected<std::unique_ptr<GridNumbersWindows>, std::string> GridNumbersWindows::Open(Gui::GuiHost& host)
{
    return Opened(std::unique_ptr<GridNumbersWindows>(new GridNumbersWindows()), host, GridNumbersDocuments);
}

void GridNumbersWindows::Show(const Hud::GridNumbersView& view, const Render::CanvasTransform& canvas)
{
    Lay(view, canvas);
}

} // namespace Client::GameGui
