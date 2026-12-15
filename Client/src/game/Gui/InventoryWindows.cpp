#include "Gui/InventoryWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Hud/InventoryView.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Hud::InventoryHelp;
using Hud::InventoryLayer;
using Hud::InventoryPlace;
using Hud::InventoryView;

// The places the game asks about (the table of inventory Task 4): the window's corner and size, the grid, the twelve
// slots, the three buttons at its foot and the set's label.
constexpr std::string_view WindowZone = "inventory";
constexpr std::string_view GridZone = "grid";
constexpr std::string_view EquipmentZone = "equipment";
constexpr std::string_view CloseZone = "close";
constexpr std::string_view RepairZone = "repair";
constexpr std::string_view ShopZone = "shop";
constexpr std::string_view SetLabelZone = "setLabel";
constexpr std::array<std::string_view, 7> InventoryZones{WindowZone, GridZone, EquipmentZone, CloseZone,
                                                         RepairZone, ShopZone, SetLabelZone};

constexpr std::size_t Slots = Kernel::OwnEquipmentSlotCount;

struct HelpNames
{
    std::string_view shown;
    std::string_view text;
};

template <typename Visit>
void EachHelpField(const HelpNames& names, InventoryHelp& shown, const InventoryHelp& view, Visit& visit)
{
    visit(names.shown, shown.shown, view.shown);
    visit(names.text, shown.text, view.text);
}

// A cell of the grid as `item.<name>` in data-for.
struct EachCellField
{
    template <typename Cell, typename Visit>
    void operator()(Cell& shown, const InventoryCellFields& view, Visit& visit) const
    {
        visit("filled", shown.filled, view.filled);
        visit("mark", shown.mark, view.mark);
    }
};

// A number over an item as `item.<name>` in data-for.
struct EachCountField
{
    template <typename Count, typename Visit>
    void operator()(Count& shown, const InventoryCountFields& view, Visit& visit) const
    {
        visit("column", shown.column, view.column);
        visit("row", shown.row, view.row);
        visit("value", shown.value, view.value);
        visit("bundle", shown.bundle, view.bundle);
    }
};

using CellRecords = FieldList<InventoryCellFields, EachCellField>;
using CountRecords = FieldList<InventoryCountFields, EachCountField>;

// 18, but the helps.
template <typename Visit>
void EachWindowField(InventoryFields& shown, const InventoryFields& view, const CellRecords& cells, Visit& visit)
{
    visit("neighborOpen", shown.neighborOpen, view.neighborOpen);
    static const auto equipmentNames = ArrayFieldNames<Slots>("equipment");
    EachArrayField(equipmentNames, shown.equipment, view.equipment, visit);
    visit("helmetShown", shown.helmetShown, view.helmetShown);
    visit("cells", cells, view.cells);
    visit("title", shown.title, view.title);
    visit("zenLabel", shown.zenLabel, view.zenLabel);
    visit("zenAmount", shown.zenAmount, view.zenAmount);
    visit("zenKind", shown.zenKind, view.zenKind);
    visit("closeShown", shown.closeShown, view.closeShown);
    visit("repairShown", shown.repairShown, view.repairShown);
    visit("repairOn", shown.repairOn, view.repairOn);
    visit("shopShown", shown.shopShown, view.shopShown);
    visit("shopOpen", shown.shopOpen, view.shopOpen);
    visit("setLabel", shown.setLabel, view.setLabel);
    visit("setLit", shown.setLit, view.setLit);
}

// 18's helps, which depend on where the window stands this frame.
template <typename Visit> void EachHelpFields(InventoryFields& shown, const InventoryFields& view, Visit& visit)
{
    EachHelpField({"closeHelpShown", "closeHelpText"}, shown.closeHelp, view.closeHelp, visit);
    EachHelpField({"repairHelpShown", "repairHelpText"}, shown.repairHelp, view.repairHelp, visit);
    EachHelpField({"shopHelpShown", "shopHelpText"}, shown.shopHelp, view.shopHelp, visit);
}

// 28.
template <typename Visit>
void EachNumbersField(InventoryFields& shown, const InventoryFields& view, const CountRecords& counts, Visit& visit)
{
    visit("gridLeft", shown.gridLeft, view.gridLeft);
    visit("gridTop", shown.gridTop, view.gridTop);
    visit("counts", counts, view.counts);
}

template <typename Visit>
void EachField(InventoryLayer layer, bool withHelps, InventoryFields& shown, const InventoryFields& view,
               const CellRecords& cells, const CountRecords& counts, Visit& visit)
{
    switch (layer)
    {
    case InventoryLayer::Window:
        EachWindowField(shown, view, cells, visit);
        if (withHelps)
            EachHelpFields(shown, view, visit);
        return;
    case InventoryLayer::Numbers:
        EachNumbersField(shown, view, counts, visit);
        return;
    }
}

constexpr std::array<InventoryLayer, 2> Layers{InventoryLayer::Window, InventoryLayer::Numbers};

std::size_t IndexOf(InventoryLayer layer)
{
    return static_cast<std::size_t>(layer);
}

InventoryFields FieldsOf(const InventoryView& view)
{
    InventoryFields fields;
    fields.neighborOpen = view.neighborOpen;
    for (std::size_t slot = 0; slot < Slots; ++slot)
        fields.equipment[slot] = std::string(KindOf(view.equipment[slot]));
    fields.helmetShown = view.helmetShown;
    fields.cells.reserve(view.cells.size());
    for (const Hud::InventoryCell& cell : view.cells)
        fields.cells.push_back({.filled = cell.filled, .mark = std::string(KindOf(cell.mark))});
    fields.title = view.title;
    fields.zenLabel = view.zenLabel;
    fields.zenAmount = view.zenAmount;
    fields.zenKind = std::string(KindOf(view.zenKind));
    fields.closeShown = view.closeShown;
    fields.repairShown = view.repairShown;
    fields.repairOn = view.repairOn;
    fields.shopShown = view.shopShown;
    fields.shopOpen = view.shopOpen;
    fields.closeHelp = view.closeHelp;
    fields.repairHelp = view.repairHelp;
    fields.shopHelp = view.shopHelp;
    fields.setLabel = view.setLabel;
    fields.setLit = view.setLit;
    fields.gridLeft = view.gridLeft;
    fields.gridTop = view.gridTop;
    fields.counts.reserve(view.counts.size());
    for (const Hud::InventoryCount& count : view.counts)
        fields.counts.push_back(
            {.column = count.column, .row = count.row, .value = count.value, .bundle = count.bundle});
    return fields;
}

// A zone's sides as whole units, truncated as the original's integers are, from the corner.
Kernel::LayoutBox LayoutBoxOf(const Gui::GuiBox& box, std::int32_t cornerX, std::int32_t cornerY)
{
    const std::int32_t left = Math::Truncate(box.left);
    const std::int32_t top = Math::Truncate(box.top);
    return Kernel::LayoutBox{.left = left - cornerX,
                             .top = top - cornerY,
                             .width = Math::Truncate(box.right) - left,
                             .height = Math::Truncate(box.bottom) - top};
}
} // namespace

std::string_view KindOf(Ui::ItemMark mark)
{
    switch (mark)
    {
    case Ui::ItemMark::Normal:
        return "normal";
    case Ui::ItemMark::Grey:
        return "gris";
    case Ui::ItemMark::Over:
        return "encima";
    case Ui::ItemMark::Refused:
        return "rechazada";
    case Ui::ItemMark::Jewel:
        return "joya";
    case Ui::ItemMark::Worn:
        return "gastada";
    case Ui::ItemMark::VeryWorn:
        return "muy-gastada";
    case Ui::ItemMark::NearlyBroken:
        return "casi-rota";
    case Ui::ItemMark::Broken:
        return "rota";
    }
    return "normal";
}

std::string_view KindOf(Ui::ZenKind kind)
{
    switch (kind)
    {
    case Ui::ZenKind::Little:
        return "poco";
    case Ui::ZenKind::HundredThousand:
        return "cien-mil";
    case Ui::ZenKind::Million:
        return "millon";
    case Ui::ZenKind::TenMillion:
        return "diez-millones";
    }
    return "poco";
}

InventoryModel::InventoryModel()
{
    FieldBinder bind(m_model);
    const CellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    const CountRecords counts{.shown = m_shown.counts, .records = m_counts, .each = {}};
    for (const InventoryLayer layer : Layers)
        EachField(layer, true, m_shown, m_shown, cells, counts, bind);
    for (const std::string_view zone : InventoryZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& InventoryModel::Model()
{
    return m_model;
}

void InventoryModel::Fill(InventoryLayer layer, const InventoryView& view, bool withHelps)
{
    FieldFiller fill(m_model);
    const CellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    const CountRecords counts{.shown = m_shown.counts, .records = m_counts, .each = {}};
    EachField(layer, withHelps, m_shown, FieldsOf(view), cells, counts, fill);
}

Core::Expected<std::unique_ptr<InventoryWindows>, std::string> InventoryWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<InventoryWindows> windows(new InventoryWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), InventoryDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

InventoryWindows::InventoryWindows() = default;

InventoryWindows::~InventoryWindows() = default;

std::optional<InventoryPlace> InventoryWindows::Place(const InventoryView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(InventoryLayer::Window, view, false);
    m_layers->Show(IndexOf(InventoryLayer::Window), canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(WindowZone);
    if (!window.has_value())
        return std::nullopt;
    InventoryPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    Kernel::InventoryLayout& layout = place.layout;
    layout.width = corner.width;
    layout.height = corner.height;
    const auto read = [this, &place](std::string_view zone, int index, Kernel::LayoutBox& box)
    {
        if (const std::optional<Gui::GuiBox> found = m_layers->ZoneBox(zone, index))
            box = LayoutBoxOf(*found, place.x, place.y);
    };
    read(GridZone, -1, layout.grid);
    for (std::size_t slot = 0; slot < Slots; ++slot)
        read(EquipmentZone, static_cast<int>(slot), layout.equipment[slot]);
    read(CloseZone, -1, layout.close);
    read(RepairZone, -1, layout.repair);
    read(ShopZone, -1, layout.shop);
    read(SetLabelZone, -1, layout.setLabel);
    return place;
}

void InventoryWindows::Show(InventoryLayer layer, const InventoryView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, view);
    m_layers->Show(IndexOf(layer), canvas);
}

void InventoryWindows::Draw(InventoryLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(IndexOf(layer), canvas, list);
}
} // namespace Client::GameGui
