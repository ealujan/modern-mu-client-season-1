#include "Gui/NpcShopWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/InventoryWindows.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>
#include <utility>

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

NpcShopModel::NpcShopModel()
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachShopField(m_shown, m_shown, cells, bind);
    NameWindowZones(m_model, ShopZones);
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
    ReadWindowZones(*m_layers, ShopZones, layout);
    return layout;
}

void NpcShopWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
