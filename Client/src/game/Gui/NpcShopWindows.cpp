#include "Gui/NpcShopWindows.h"

#include "Core/Expected.h"
#include "Gui/FieldsModel.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/InventoryWindows.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>

namespace Client::GameGui
{
namespace
{
constexpr std::array<WindowZoneBox<Kernel::ShopLayout>, 6> ShopZones{{{"grid", &Kernel::ShopLayout::grid},
                                                                      {"sell-area", &Kernel::ShopLayout::sellArea},
                                                                      {"buy", &Kernel::ShopLayout::buy},
                                                                      {"sell", &Kernel::ShopLayout::sell},
                                                                      {"repair", &Kernel::ShopLayout::repair},
                                                                      {"repair-all", &Kernel::ShopLayout::repairAll}}};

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
    fields.cells = GridCellFieldsOf(view.cells);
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

NpcShopModel::NpcShopModel() : FieldsModel(NpcShopModelName)
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachShopField(m_shown, m_shown, cells, bind);
    NameWindowZones(m_model, ShopZones);
}

void NpcShopModel::Fill(const Npc::ShopView& view)
{
    FieldFiller fill(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachShopField(m_shown, FieldsOf(view), cells, fill);
}

Core::Expected<std::unique_ptr<NpcShopWindows>, std::string> NpcShopWindows::Open(Gui::GuiHost& host)
{
    return Opened(std::unique_ptr<NpcShopWindows>(new NpcShopWindows()), host, NpcShopDocuments);
}

Kernel::ShopLayout NpcShopWindows::Show(const Npc::ShopView& view, const Render::CanvasTransform& canvas)
{
    Lay(view, canvas);
    return LayoutOf(*m_layers, ShopZones);
}

} // namespace Client::GameGui
