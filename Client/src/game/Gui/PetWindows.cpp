#include "Gui/PetWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Pets::PetLayer;
using Pets::PetView;

// The places the game asks about: the window's corner and size, the pet button, the two tabs (the one not chosen and
// the chosen one), the close button's click and the raven's commands.
constexpr std::string_view WindowZone = "mascota";
constexpr std::string_view ButtonZone = "boton";
constexpr std::string_view TabZone = "pestana";
constexpr std::string_view ChosenTabZone = "pestana-elegida";
constexpr std::string_view CloseZone = "cerrar";
constexpr std::string_view CommandZone = "orden";
constexpr std::array<std::string_view, 6> PetZones{WindowZone,    ButtonZone, TabZone,
                                                   ChosenTabZone, CloseZone,  CommandZone};

// The raven's commands every 28 from y = 260 (0x4155c8..0x4157af), from the window's corner.
constexpr int FirstCommandTop = 260;
constexpr int CommandStep = 28;

template <typename Item, typename Visit> void EachItemPetField(Item& shown, const PetItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
    visit("top", shown.top, view.top);
    visit("lacking", shown.lacking, view.lacking);
}

// The pet button and the window's head.
template <typename Visit> void EachHeadField(PetFields& shown, const PetFields& view, Visit& visit)
{
    visit("characterOpen", shown.characterOpen, view.characterOpen);
    visit("windowOpen", shown.windowOpen, view.windowOpen);
    visit("buttonHelpShown", shown.buttonHelpShown, view.buttonHelpShown);
    visit("buttonHelpText", shown.buttonHelpText, view.buttonHelpText);
    visit("tab", shown.tab, view.tab);
    visit("title", shown.title, view.title);
    visit("horseName", shown.horseName, view.horseName);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
}

// The tab's pet. `lines` and `commands` are the records of their lists.
template <typename Visit, typename List>
void EachTabField(PetFields& shown, const PetFields& view, const List& lines, const List& commands, Visit& visit)
{
    visit("content", shown.content, view.content);
    visit("name", shown.name, view.name);
    visit("missing", shown.missing, view.missing);
    visit("level", shown.level, view.level);
    visit("lines", lines, view.lines);
    visit("durabilityTop", shown.durabilityTop, view.durabilityTop);
    visit("durabilityWidth", shown.durabilityWidth, view.durabilityWidth);
    visit("commandsShown", shown.commandsShown, view.commandsShown);
    visit("commandsTitle", shown.commandsTitle, view.commandsTitle);
    visit("commands", commands, view.commands);
    visit("commandHelp", shown.commandHelp, view.commandHelp);
    visit("commandHelpText", shown.commandHelpText, view.commandHelpText);
}

// The raven's label.
template <typename Visit> void EachRavenField(PetFields& shown, const PetFields& view, Visit& visit)
{
    visit("ravenShown", shown.ravenShown, view.ravenShown);
    visit("ravenName", shown.ravenName, view.ravenName);
    visit("ravenNameEnd", shown.ravenNameEnd, view.ravenNameEnd);
    visit("ravenLeft", shown.ravenLeft, view.ravenLeft);
    visit("orderLeft", shown.orderLeft, view.orderLeft);
    visit("orderU", shown.orderU, view.orderU);
    visit("orderV", shown.orderV, view.orderV);
    visit("gaugeFill", shown.gaugeFill, view.gaugeFill);
    visit("orderHelpShown", shown.orderHelpShown, view.orderHelpShown);
    visit("orderHelpText", shown.orderHelpText, view.orderHelpText);
}

template <typename Visit>
void EachField(PetFields& shown, const PetFields& view, std::vector<Gui::GuiRecord>& lines,
               std::vector<Gui::GuiRecord>& commands, Visit& visit)
{
    const auto each = [](auto& item, const PetItem& other, auto& itemVisit)
    { EachItemPetField(item, other, itemVisit); };
    const FieldList<PetItem, decltype(each)> lineList{.shown = shown.lines, .records = lines, .each = each};
    const FieldList<PetItem, decltype(each)> commandList{.shown = shown.commands, .records = commands, .each = each};
    EachHeadField(shown, view, visit);
    EachTabField(shown, view, lineList, commandList, visit);
    EachRavenField(shown, view, visit);
}

std::string ContentKind(Pets::PetContent content)
{
    switch (content)
    {
    case Pets::PetContent::None:
        return "nada";
    case Pets::PetContent::Horse:
        return "caballo";
    case Pets::PetContent::NoHorse:
        return "sin-caballo";
    case Pets::PetContent::Raven:
        return "cuervo";
    case Pets::PetContent::NoRaven:
        return "sin-cuervo";
    }
    return "nada";
}

void FillTheWindowFields(PetFields& fields, const PetView& view)
{
    fields.characterOpen = view.characterOpen;
    fields.windowOpen = view.windowOpen;
    fields.buttonHelpShown = view.buttonHelp.shown;
    fields.buttonHelpText = view.buttonHelp.text;
    fields.tab = view.tab;
    fields.title = view.title;
    fields.horseName = view.horseName;
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    fields.content = ContentKind(view.content);
    fields.name = view.name;
    fields.missing = view.missing;
    fields.level = view.level;
    for (const Pets::PetLine& line : view.lines)
        fields.lines.push_back(PetItem{.text = line.text, .top = line.top, .lacking = line.lacking});
    fields.durabilityTop = view.durabilityTop;
    fields.durabilityWidth = view.durabilityWidth;
    fields.commandsShown = view.commandsShown;
    fields.commandsTitle = view.commandsTitle;
    if (view.commandsShown)
    {
        for (std::size_t command = 0; command < view.commands.size(); ++command)
            fields.commands.push_back(PetItem{.text = view.commands[command],
                                              .top = FirstCommandTop + static_cast<int>(command) * CommandStep});
    }
    fields.commandHelp = view.commandHelp;
    fields.commandHelpText = view.commandHelpText;
}

PetFields FieldsOf(const PetView& view)
{
    PetFields fields;
    FillTheWindowFields(fields, view);
    fields.ravenShown = view.ravenShown;
    fields.ravenName = view.ravenName;
    fields.ravenNameEnd = view.ravenNameEnd;
    fields.ravenLeft = view.ravenLeft;
    fields.orderLeft = view.orderLeft;
    fields.orderU = view.orderU;
    fields.orderV = view.orderV;
    fields.gaugeFill = view.gaugeFill;
    fields.orderHelpShown = view.orderHelp.shown;
    fields.orderHelpText = view.orderHelp.text;
    return fields;
}
} // namespace

PetModel::PetModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_lines, m_commands, bind);
    for (const std::string_view zone : PetZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& PetModel::Model()
{
    return m_model;
}

void PetModel::Fill(const PetView& view)
{
    FieldFiller fill(m_model);
    EachField(m_shown, FieldsOf(view), m_lines, m_commands, fill);
}

Core::Expected<std::unique_ptr<PetWindows>, std::string> PetWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<PetWindows> windows(new PetWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), PetDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

PetWindows::PetWindows() = default;

PetWindows::~PetWindows() = default;

std::optional<Kernel::PetLayout> PetWindows::Show(PetLayer layer, const PetView& view,
                                                  const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(static_cast<std::size_t>(layer), canvas);
    if (layer != PetLayer::Window)
        return std::nullopt;
    return LayoutNow();
}

std::optional<Kernel::PetLayout> PetWindows::LayoutNow() const
{
    constexpr auto Window = static_cast<std::size_t>(PetLayer::Window);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(Window, WindowZone);
    if (!window.has_value())
        return std::nullopt;
    Kernel::PetLayout layout;
    layout.window = LayoutBoxOf(*window, 0, 0);
    // The button is a screen place; the rest are from the window's corner.
    if (const std::optional<Gui::GuiBox> button = m_layers->ZoneBox(Window, ButtonZone))
        layout.button = LayoutBoxOf(*button, 0, 0);
    const auto read = [this, &layout](std::string_view zone, int index, Kernel::LayoutBox& box)
    {
        if (const std::optional<Gui::GuiBox> found = m_layers->ZoneBox(Window, zone, index))
            box = LayoutBoxOf(*found, layout.window.left, layout.window.top);
    };
    for (std::size_t tab = 0; tab < layout.tabs.size(); ++tab)
    {
        read(TabZone, static_cast<int>(tab), layout.tabs[tab]);
        read(ChosenTabZone, static_cast<int>(tab), layout.chosenTabs[tab]);
    }
    read(CloseZone, -1, layout.close);
    for (std::size_t command = 0; command < layout.commands.size(); ++command)
        read(CommandZone, static_cast<int>(command), layout.commands[command]);
    return layout;
}

void PetWindows::Draw(PetLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(layer), canvas, list);
}
} // namespace Client::GameGui
