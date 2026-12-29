#include "Gui/PersonalShopWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/InventoryWindows.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Hud/PersonalShopView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <format>
#include <memory>
#include <string>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::array<WindowZoneBox<Kernel::PersonalShopLayout>, 4> PersonalShopZones{
    {{"grid", &Kernel::PersonalShopLayout::grid},
     {"open", &Kernel::PersonalShopLayout::open},
     {"close", &Kernel::PersonalShopLayout::close},
     {"title", &Kernel::PersonalShopLayout::title}}};

// The strip, the title and the buttons.
template <typename Visit>
void EachTopField(PersonalShopFields& shown, const PersonalShopFields& view, const GridCellRecords& cells, Visit& visit)
{
    visit("cells", cells, view.cells);
    visit("title", shown.title, view.title);
    visit("own", shown.own, view.own);
    visit("open", shown.open, view.open);
    visit("status", shown.status, view.status);
    visit("statusHeight", shown.statusHeight, view.statusHeight);
    visit("name", shown.name, view.name);
    visit("priceShown", shown.priceShown, view.priceShown);
    visit("price", shown.price, view.price);
    visit("priceKind", shown.priceKind, view.priceKind);
    visit("openLabel", shown.openLabel, view.openLabel);
    visit("closeLabel", shown.closeLabel, view.closeLabel);
}

// The warning and the lines.
template <typename Visit> void EachLineField(PersonalShopFields& shown, const PersonalShopFields& view, Visit& visit)
{
    visit("pulse", shown.pulse, view.pulse);
    visit("warning", shown.warning, view.warning);
    visit("linesShown", shown.linesShown, view.linesShown);
    visit("firstLine", shown.firstLine, view.firstLine);
    visit("secondLine", shown.secondLine, view.secondLine);
    visit("thirdLine", shown.thirdLine, view.thirdLine);
    visit("fourthLine", shown.fourthLine, view.fourthLine);
    visit("fifthLine", shown.fifthLine, view.fifthLine);
    visit("firstPulsing", shown.firstPulsing, view.firstPulsing);
    visit("secondPulsing", shown.secondPulsing, view.secondPulsing);
}

PersonalShopFields FieldsOf(const Hud::PersonalShopView& view)
{
    PersonalShopFields fields;
    fields.cells = GridCellFieldsOf(view.cells);
    fields.title = view.title;
    fields.own = view.own;
    fields.open = view.open;
    fields.status = view.status;
    fields.statusHeight = view.statusHeight;
    fields.name = view.name;
    fields.priceShown = view.price.shown;
    fields.price = view.price.zen;
    fields.priceKind = std::string(KindOf(view.price.kind));
    fields.openLabel = view.openLabel;
    fields.closeLabel = view.closeLabel;
    fields.pulse = std::format("{:02x}", view.pulseAlpha);
    fields.warning = view.warning;
    fields.linesShown = view.linesShown;
    fields.firstLine = view.lines[0];
    fields.secondLine = view.lines[1];
    fields.thirdLine = view.lines[2];
    fields.fourthLine = view.lines[3];
    fields.fifthLine = view.lines[4];
    fields.firstPulsing = view.pulsingLines[0];
    fields.secondPulsing = view.pulsingLines[1];
    return fields;
}
} // namespace

PersonalShopModel::PersonalShopModel()
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachTopField(m_shown, m_shown, cells, bind);
    EachLineField(m_shown, m_shown, bind);
    NameWindowZones(m_model, PersonalShopZones);
}

Gui::GuiModel& PersonalShopModel::Model()
{
    return m_model;
}

void PersonalShopModel::Fill(const Hud::PersonalShopView& view)
{
    FieldFiller fill(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    const PersonalShopFields fields = FieldsOf(view);
    EachTopField(m_shown, fields, cells, fill);
    EachLineField(m_shown, fields, fill);
}

Core::Expected<std::unique_ptr<PersonalShopWindows>, std::string> PersonalShopWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<PersonalShopWindows> windows(new PersonalShopWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), PersonalShopDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

PersonalShopWindows::PersonalShopWindows() = default;

PersonalShopWindows::~PersonalShopWindows() = default;

Kernel::PersonalShopLayout PersonalShopWindows::Show(const Hud::PersonalShopView& view,
                                                     const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    Kernel::PersonalShopLayout layout;
    ReadWindowZones(*m_layers, PersonalShopZones, layout);
    return layout;
}

void PersonalShopWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
