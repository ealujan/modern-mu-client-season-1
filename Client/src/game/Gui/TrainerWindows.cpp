#include "Gui/TrainerWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::string_view MenuZone = "menu-button";
constexpr std::string_view RecoveryZone = "recovery-button";
constexpr std::string_view CloseZone = "close";
constexpr std::string_view CloseHelpZone = "close-help";
constexpr std::string_view GridZone = "grid";
constexpr std::string_view MixZone = "mix";
// The menu's button that is not drawn (call 7).
constexpr std::size_t UndrawnButton = 2;

struct ButtonNames
{
    std::string_view label;
    std::string_view look;
    std::string_view price;
    std::string_view priceLook;
    std::string_view bold;
};

constexpr std::array<ButtonNames, 2> Buttons{
    {{"label0", "look0", "price0", "priceLook0", "bold0"}, {"label1", "look1", "price1", "priceLook1", "bold1"}}};

template <typename Visit> void EachTrainerField(TrainerFields& shown, const TrainerFields& view, Visit& visit)
{
    visit("recovery", shown.recovery, view.recovery);
    visit("title", shown.title, view.title);
    visit("line", shown.line, view.line);
    visit("name", shown.name, view.name);
    for (std::size_t at = 0; at < Buttons.size(); ++at)
    {
        visit(Buttons[at].label, shown.buttons[at].label, view.buttons[at].label);
        visit(Buttons[at].look, shown.buttons[at].look, view.buttons[at].look);
        visit(Buttons[at].price, shown.buttons[at].price, view.buttons[at].price);
        visit(Buttons[at].priceLook, shown.buttons[at].priceLook, view.buttons[at].priceLook);
        visit(Buttons[at].bold, shown.buttons[at].bold, view.buttons[at].bold);
    }
    EachHelpField({"closeHelpShown", "closeHelpText"}, shown.closeHelp, view.closeHelp, visit);
}

template <typename Visit>
void EachTrainerBoxField(TrainerBoxFields& shown, const TrainerBoxFields& view, const GridCellRecords& cells,
                         Visit& visit)
{
    visit("cells", cells, view.cells);
    visit("title", shown.title, view.title);
    visit("tax", shown.tax, view.tax);
    visit("name", shown.name, view.name);
    visit("nameKind", shown.nameKind, view.nameKind);
    visit("rate", shown.rate, view.rate);
    visit("price", shown.price, view.price);
    visit("jewel", shown.jewel, view.jewel);
    visit("jewelSecond", shown.jewelSecond, view.jewelSecond);
    visit("mixPressed", shown.mixPressed, view.mixPressed);
    EachHelpField({"mixHelpShown", "mixHelpText"}, shown.mixHelp, view.mixHelp, visit);
    EachHelpField({"closeHelpShown", "closeHelpText"}, shown.closeHelp, view.closeHelp, visit);
}

std::string_view KindOfLabel(PetTrainer::TrainerLabel look)
{
    switch (look)
    {
    case PetTrainer::TrainerLabel::Hovered:
        return "encima";
    case PetTrainer::TrainerLabel::NoPet:
        return "sin-mascota";
    case PetTrainer::TrainerLabel::Normal:
        break;
    }
    return "normal";
}

std::string_view KindOfPrice(PetTrainer::TrainerPrice look)
{
    switch (look)
    {
    case PetTrainer::TrainerPrice::NoPet:
        return "sin-mascota";
    case PetTrainer::TrainerPrice::Short:
        return "falta";
    case PetTrainer::TrainerPrice::Normal:
        break;
    }
    return "normal";
}

TrainerFields FieldsOf(const PetTrainer::TrainerSmallView& view)
{
    TrainerFields fields{.recovery = view.recovery,
                         .title = view.title,
                         .line = view.line,
                         .name = view.name,
                         .buttons = {},
                         .closeHelp = view.closeHelp};
    for (std::size_t at = 0; at < fields.buttons.size(); ++at)
    {
        const PetTrainer::TrainerButtonView& button = view.buttons[at];
        fields.buttons[at] = {.label = button.label,
                              .look = std::string(KindOfLabel(button.look)),
                              .price = button.price,
                              .priceLook = std::string(KindOfPrice(button.priceLook)),
                              .bold = button.bold};
    }
    return fields;
}

TrainerBoxFields FieldsOf(const PetTrainer::TrainerBoxView& view)
{
    return {.cells = GridCellFieldsOf(view.cells),
            .title = view.title,
            .tax = view.tax,
            .name = view.name,
            .nameKind = view.named ? "mezcla" : "nada",
            .rate = view.rate,
            .price = view.price,
            .jewel = view.jewel,
            .jewelSecond = view.jewelSecond,
            .mixPressed = view.mixPressed,
            .mixHelp = view.mixHelp,
            .closeHelp = view.closeHelp};
}

// The zone's screen place into `box`, which a document without it leaves as it came.
void Read(const DocumentLayers& layers, std::string_view zone, Kernel::LayoutBox& box, int index = -1)
{
    if (const std::optional<Gui::GuiBox> found = layers.ZoneBox(zone, index))
        box = LayoutBoxOf(*found, 0, 0);
}

// The menu's and the recovery's places into `layout`.
void ReadSmallZones(const DocumentLayers& layers, Kernel::TrainerLayout& layout)
{
    const Kernel::TrainerLayout original{};
    layout.small = original.small;
    layout.menu = original.menu;
    layout.menu[UndrawnButton] = {};
    layout.recovery = original.recovery;
    layout.smallClose = original.smallClose;
    layout.smallCloseHelp = original.smallCloseHelp;
    Read(layers, WindowZoneName, layout.small);
    for (std::size_t at = 0; at < layout.menu.size(); ++at)
        Read(layers, MenuZone, layout.menu[at], static_cast<int>(at));
    for (std::size_t at = 0; at < layout.recovery.size(); ++at)
        Read(layers, RecoveryZone, layout.recovery[at], static_cast<int>(at));
    Read(layers, CloseZone, layout.smallClose);
    Read(layers, CloseHelpZone, layout.smallCloseHelp);
}

void ReadBoxZones(const DocumentLayers& layers, Kernel::TrainerLayout& layout)
{
    const Kernel::TrainerLayout original{};
    layout.box = original.box;
    layout.grid = original.grid;
    layout.mix = original.mix;
    layout.boxClose = original.boxClose;
    Read(layers, WindowZoneName, layout.box);
    Read(layers, GridZone, layout.grid);
    Read(layers, MixZone, layout.mix);
    Read(layers, CloseZone, layout.boxClose);
}
} // namespace

TrainerModel::TrainerModel()
{
    FieldBinder bind(m_model);
    EachTrainerField(m_shown, m_shown, bind);
    for (const std::string_view zone : {WindowZoneName, MenuZone, RecoveryZone, CloseZone, CloseHelpZone})
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& TrainerModel::Model()
{
    return m_model;
}

void TrainerModel::Fill(const PetTrainer::TrainerSmallView& view)
{
    FieldFiller fill(m_model);
    EachTrainerField(m_shown, FieldsOf(view), fill);
}

TrainerBoxModel::TrainerBoxModel()
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachTrainerBoxField(m_shown, m_shown, cells, bind);
    for (const std::string_view zone : {WindowZoneName, GridZone, MixZone, CloseZone})
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& TrainerBoxModel::Model()
{
    return m_model;
}

void TrainerBoxModel::Fill(const PetTrainer::TrainerBoxView& view)
{
    FieldFiller fill(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachTrainerBoxField(m_shown, FieldsOf(view), cells, fill);
}

Core::Expected<std::unique_ptr<TrainerWindows>, std::string> TrainerWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<TrainerWindows> windows(new TrainerWindows());
    auto smallLayers = DocumentLayers::Open(host, windows->m_small.Model(), TrainerDocuments);
    if (!smallLayers.HasValue())
        return Core::Unexpected(std::move(smallLayers).Error());
    windows->m_smallLayers = std::move(smallLayers).Value();
    auto boxLayers = DocumentLayers::Open(host, windows->m_box.Model(), TrainerBoxDocuments);
    if (!boxLayers.HasValue())
        return Core::Unexpected(std::move(boxLayers).Error());
    windows->m_boxLayers = std::move(boxLayers).Value();
    return windows;
}

TrainerWindows::TrainerWindows() = default;

TrainerWindows::~TrainerWindows() = default;

Kernel::TrainerLayout TrainerWindows::Show(const PetTrainer::TrainerSmallView& view,
                                           const Render::CanvasTransform& canvas)
{
    m_small.Fill(view);
    m_smallLayers->Show(0, canvas);
    m_boxShown = false;
    ReadSmallZones(*m_smallLayers, m_layout);
    return m_layout;
}

Kernel::TrainerLayout TrainerWindows::Show(const PetTrainer::TrainerBoxView& view,
                                           const Render::CanvasTransform& canvas)
{
    m_box.Fill(view);
    m_boxLayers->Show(0, canvas);
    m_boxShown = true;
    ReadBoxZones(*m_boxLayers, m_layout);
    return m_layout;
}

void TrainerWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    DocumentLayers& shown = m_boxShown ? *m_boxLayers : *m_smallLayers;
    shown.Draw(0, canvas, list);
}
} // namespace Client::GameGui
