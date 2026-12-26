#pragma once

#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiModel.h"
#include "Gui/InventoryWindows.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the NPC windows' bindings share (interface step 6, shop family): a help's two fields, a grid's cells and the
// zones of a window whose boxes count from its corner.
namespace Client::GameGui
{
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

[[nodiscard]] inline std::vector<GridCellFields> GridCellFieldsOf(const std::vector<Ui::GridCell>& cells)
{
    std::vector<GridCellFields> fields;
    fields.reserve(cells.size());
    for (const Ui::GridCell& cell : cells)
        fields.push_back({.filled = cell.filled, .mark = std::string(KindOf(cell.mark))});
    return fields;
}

// A zone of a window and the box of its layout that it gives.
template <typename Layout> struct WindowZoneBox
{
    std::string_view zone;
    Kernel::LayoutBox Layout::*box;
};

inline constexpr std::string_view WindowZoneName = "window";

// The model's zones: "window" and `zones`.
template <typename Layout, std::size_t Count>
void NameWindowZones(Gui::GuiModel& model, const std::array<WindowZoneBox<Layout>, Count>& zones)
{
    model.Zone(std::string(WindowZoneName));
    for (const WindowZoneBox<Layout>& zone : zones)
        model.Zone(std::string(zone.zone));
}

// The places the document's zones give into `layout`: the window where it stands, the others from its corner. A zone
// the document lacks or hides leaves the box as it came.
template <typename Layout, std::size_t Count>
void ReadWindowZones(const DocumentLayers& layers, const std::array<WindowZoneBox<Layout>, Count>& zones,
                     Layout& layout)
{
    if (const std::optional<Gui::GuiBox> window = layers.ZoneBox(WindowZoneName))
        layout.window = LayoutBoxOf(*window, 0, 0);
    for (const WindowZoneBox<Layout>& zone : zones)
    {
        if (const std::optional<Gui::GuiBox> found = layers.ZoneBox(zone.zone))
            layout.*zone.box = LayoutBoxOf(*found, layout.window.left, layout.window.top);
    }
}
} // namespace Client::GameGui
