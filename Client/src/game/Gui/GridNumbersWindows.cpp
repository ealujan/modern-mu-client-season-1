#include "Gui/GridNumbersWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Hud/GridNumbersView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <memory>
#include <string>
#include <utility>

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

GridNumbersModel::GridNumbersModel()
{
    FieldBinder bind(m_model);
    const GridNumberRecords numbers{.shown = m_shown, .records = m_numbers, .each = {}};
    bind("numbers", numbers, m_shown);
}

Gui::GuiModel& GridNumbersModel::Model()
{
    return m_model;
}

void GridNumbersModel::Fill(const Hud::GridNumbersView& view)
{
    FieldFiller fill(m_model);
    const GridNumberRecords numbers{.shown = m_shown, .records = m_numbers, .each = {}};
    fill("numbers", numbers, view.numbers);
}

Core::Expected<std::unique_ptr<GridNumbersWindows>, std::string> GridNumbersWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<GridNumbersWindows> windows(new GridNumbersWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), GridNumbersDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

GridNumbersWindows::GridNumbersWindows() = default;

GridNumbersWindows::~GridNumbersWindows() = default;

void GridNumbersWindows::Show(const Hud::GridNumbersView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
}

void GridNumbersWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
