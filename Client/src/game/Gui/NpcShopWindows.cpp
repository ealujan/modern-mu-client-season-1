#include "Gui/NpcShopWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/InventoryWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::string_view WindowZone = "window";
constexpr std::string_view GridZone = "grid";
constexpr std::string_view SellAreaZone = "sell-area";
constexpr std::string_view BuyZone = "buy";
constexpr std::string_view SellZone = "sell";
constexpr std::string_view RepairZone = "repair";
constexpr std::string_view RepairAllZone = "repair-all";
constexpr std::array<std::string_view, 7> ShopZones{WindowZone, GridZone,   SellAreaZone, BuyZone,
                                                    SellZone,   RepairZone, RepairAllZone};

struct HelpNames
{
    std::string_view shown;
    std::string_view text;
};

template <typename Visit>
void EachHelpField(const HelpNames& names, Ui::HelpView& shown, const Ui::HelpView& view, Visit& visit)
{
    visit(names.shown, shown.shown, view.shown);
    visit(names.text, shown.text, view.text);
}

template <typename Visit>
void EachShopField(NpcShopFields& shown, const NpcShopFields& view, const GridCellRecords& cells, Visit& visit)
{
    visit("cells", cells, view.cells);
    visit("title", shown.title, view.title);
    visit("tax", shown.tax, view.tax);
    visit("buying", shown.buying, view.buying);
    visit("selling", shown.selling, view.selling);
    EachHelpField({"buyHelpShown", "buyHelpText"}, shown.buyHelp, view.buyHelp, visit);
    EachHelpField({"sellHelpShown", "sellHelpText"}, shown.sellHelp, view.sellHelp, visit);
    visit("repairs", shown.repairs, view.repairs);
    visit("repairing", shown.repairing, view.repairing);
    visit("repairAllPressed", shown.repairAllPressed, view.repairAllPressed);
    EachHelpField({"repairHelpShown", "repairHelpText"}, shown.repairHelp, view.repairHelp, visit);
    EachHelpField({"repairAllHelpShown", "repairAllHelpText"}, shown.repairAllHelp, view.repairAllHelp, visit);
    visit("priceLabel", shown.priceLabel, view.priceLabel);
    visit("price", shown.price, view.price);
    visit("priceKind", shown.priceKind, view.priceKind);
}

NpcShopFields FieldsOf(const Npc::ShopView& view)
{
    NpcShopFields fields;
    fields.cells.reserve(view.cells.size());
    for (const Ui::GridCell& cell : view.cells)
        fields.cells.push_back({.filled = cell.filled, .mark = std::string(KindOf(cell.mark))});
    fields.title = view.title;
    fields.tax = view.tax;
    fields.buying = view.buying;
    fields.selling = view.selling;
    fields.buyHelp = view.buyHelp;
    fields.sellHelp = view.sellHelp;
    fields.repairs = view.repairs;
    fields.repairing = view.repairing;
    fields.repairAllPressed = view.repairAllPressed;
    fields.repairHelp = view.repairHelp;
    fields.repairAllHelp = view.repairAllHelp;
    fields.priceLabel = view.priceLabel;
    fields.price = view.price;
    fields.priceKind = std::string(KindOf(view.priceKind));
    return fields;
}
} // namespace

NpcShopModel::NpcShopModel()
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachShopField(m_shown, m_shown, cells, bind);
    for (const std::string_view zone : ShopZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& NpcShopModel::Model()
{
    return m_model;
}

void NpcShopModel::Fill(const Npc::ShopView& view)
{
    FieldFiller fill(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachShopField(m_shown, FieldsOf(view), cells, fill);
}

Core::Expected<std::unique_ptr<NpcShopWindows>, std::string> NpcShopWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<NpcShopWindows> windows(new NpcShopWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), NpcShopDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

NpcShopWindows::NpcShopWindows() = default;

NpcShopWindows::~NpcShopWindows() = default;

Kernel::ShopLayout NpcShopWindows::Show(const Npc::ShopView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    Kernel::ShopLayout layout;
    if (const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(WindowZone))
        layout.window = LayoutBoxOf(*window, 0, 0);
    const auto read = [this, &layout](std::string_view zone, Kernel::LayoutBox& box)
    {
        if (const std::optional<Gui::GuiBox> found = m_layers->ZoneBox(zone))
            box = LayoutBoxOf(*found, layout.window.left, layout.window.top);
    };
    read(GridZone, layout.grid);
    read(SellAreaZone, layout.sellArea);
    read(BuyZone, layout.buy);
    read(SellZone, layout.sell);
    read(RepairZone, layout.repair);
    read(RepairAllZone, layout.repairAll);
    return layout;
}

void NpcShopWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
