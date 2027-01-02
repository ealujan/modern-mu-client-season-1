#include "Gui/ChaosBoxWindows.h"

#include "ChaosMix/ChaosBoxView.h"
#include "Core/Expected.h"
#include "Gui/FieldsModel.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"

#include <array>
#include <memory>
#include <string>

namespace Client::GameGui
{
namespace
{
constexpr std::array<WindowZoneBox<Kernel::ChaosBoxLayout>, 2> ChaosBoxZones{
    {{"grid", &Kernel::ChaosBoxLayout::grid}, {"mix", &Kernel::ChaosBoxLayout::mix}}};

// A warning as `item.<name>` in data-for.
struct EachChaosWarningField
{
    template <typename Warning, typename Visit>
    void operator()(Warning& shown, const ChaosWarningFields& view, Visit& visit) const
    {
        visit("row", shown.row, view.row);
        visit("text", shown.text, view.text);
    }
};

using ChaosWarningRecords = FieldList<ChaosWarningFields, EachChaosWarningField>;

struct ChaosBoxRecords
{
    GridCellRecords cells;
    ChaosWarningRecords warnings;
};

template <typename Visit>
void EachChaosBoxField(ChaosBoxFields& shown, const ChaosBoxFields& view, const ChaosBoxRecords& records, Visit& visit)
{
    visit("cells", records.cells, view.cells);
    visit("title", shown.title, view.title);
    visit("tax", shown.tax, view.tax);
    visit("taxed", shown.taxed, view.taxed);
    visit("requested", shown.requested, view.requested);
    visit("name", shown.name, view.name);
    visit("nameKind", shown.nameKind, view.nameKind);
    visit("rate", shown.rate, view.rate);
    visit("rateKind", shown.rateKind, view.rateKind);
    visit("potionLine", shown.potionLine, view.potionLine);
    visit("price", shown.price, view.price);
    visit("jewel", shown.jewel, view.jewel);
    visit("jewelSecond", shown.jewelSecond, view.jewelSecond);
    visit("warnings", records.warnings, view.warnings);
    visit("mixPressed", shown.mixPressed, view.mixPressed);
    EachHelpField({"mixHelpShown", "mixHelpText"}, shown.mixHelp, view.mixHelp, visit);
}

ChaosBoxFields FieldsOf(const ChaosMix::ChaosBoxView& view)
{
    ChaosBoxFields fields{.cells = GridCellFieldsOf(view.cells),
                          .title = view.title,
                          .tax = view.tax,
                          .taxed = view.taxed,
                          .requested = view.requested,
                          .name = view.name,
                          .nameKind = view.named ? "mezcla" : "nada",
                          .rate = view.rate,
                          .rateKind = view.rateBonus ? "extra" : "normal",
                          .potionLine = view.potionLine,
                          .price = view.price,
                          .jewel = view.jewel,
                          .jewelSecond = view.jewelSecond,
                          .warnings = {},
                          .mixPressed = view.mixPressed,
                          .mixHelp = view.mixHelp};
    for (const ChaosMix::ChaosWarning& warning : view.warnings)
        fields.warnings.push_back({.row = warning.row, .text = warning.text});
    return fields;
}
} // namespace

ChaosBoxModel::ChaosBoxModel() : FieldsModel(ChaosBoxModelName)
{
    FieldBinder bind(m_model);
    const ChaosBoxRecords records{.cells = {.shown = m_shown.cells, .records = m_cells, .each = {}},
                                  .warnings = {.shown = m_shown.warnings, .records = m_warnings, .each = {}}};
    EachChaosBoxField(m_shown, m_shown, records, bind);
    NameWindowZones(m_model, ChaosBoxZones);
}

void ChaosBoxModel::Fill(const ChaosMix::ChaosBoxView& view)
{
    FieldFiller fill(m_model);
    const ChaosBoxRecords records{.cells = {.shown = m_shown.cells, .records = m_cells, .each = {}},
                                  .warnings = {.shown = m_shown.warnings, .records = m_warnings, .each = {}}};
    EachChaosBoxField(m_shown, FieldsOf(view), records, fill);
}

Core::Expected<std::unique_ptr<ChaosBoxWindows>, std::string> ChaosBoxWindows::Open(Gui::GuiHost& host)
{
    return Opened(std::unique_ptr<ChaosBoxWindows>(new ChaosBoxWindows()), host, ChaosBoxDocuments);
}

Kernel::ChaosBoxLayout ChaosBoxWindows::Show(const ChaosMix::ChaosBoxView& view, const Render::CanvasTransform& canvas)
{
    Lay(view, canvas);
    return LayoutOf(*m_layers, ChaosBoxZones);
}

} // namespace Client::GameGui
