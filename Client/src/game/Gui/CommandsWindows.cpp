#include "Gui/CommandsWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Hud/CommandsView.h"
#include "Kernel/WindowLayouts.h"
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
using Hud::CommandsPlace;
using Hud::CommandsView;

// The places the game asks about: the window's corner and size, its close button and each command's button.
constexpr std::string_view WindowZone = "commands";
constexpr std::string_view CloseZone = "close";
constexpr std::string_view CommandZone = "command";
constexpr std::array<std::string_view, 3> CommandsZones{WindowZone, CloseZone, CommandZone};

// A command as `item.<name>` in data-for.
struct EachItemField
{
    template <typename Item, typename Visit>
    void operator()(Item& shown, const CommandsItemFields& view, Visit& visit) const
    {
        visit("command", shown.command, view.command);
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
        visit("chosen", shown.chosen, view.chosen);
        visit("checked", shown.checked, view.checked);
    }
};

using ItemRecords = FieldList<CommandsItemFields, EachItemField>;

template <typename Visit>
void EachCommandsField(CommandsFields& shown, const CommandsFields& view, const ItemRecords& commands, Visit& visit)
{
    visit("title", shown.title, view.title);
    visit("commands", commands, view.commands);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
    visit("chosenName", shown.chosenName, view.chosenName);
    visit("cardShown", shown.cardShown, view.cardShown);
    visit("cardLeft", shown.cardLeft, view.cardLeft);
    visit("cardTop", shown.cardTop, view.cardTop);
    visit("cardName", shown.cardName, view.cardName);
    visit("cardKind", shown.cardKind, view.cardKind);
    visit("noticeShown", shown.noticeShown, view.noticeShown);
    visit("notice", shown.notice, view.notice);
}

CommandsFields FieldsOf(const CommandsView& view)
{
    CommandsFields fields;
    fields.title = view.title;
    // 0 is not a button.
    for (std::size_t command = 1; command < Kernel::CommandButtonCount; ++command)
    {
        const Hud::CommandsName& name = view.names[command];
        // The kind with the click pending.
        const bool pressed = name.pressed && name.kind != "normal";
        fields.commands.push_back({.command = static_cast<int>(command),
                                   .text = name.text,
                                   .kind = pressed ? std::string("apretado") : name.kind,
                                   .chosen = view.buttons[command].chosen,
                                   .checked = name.checked});
    }
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    fields.chosenName = view.chosenName;
    fields.cardShown = view.card.shown;
    fields.cardLeft = view.card.left;
    fields.cardTop = view.card.top;
    fields.cardName = view.card.name;
    fields.cardKind = view.card.kind;
    fields.noticeShown = view.noticeShown;
    fields.notice = view.notice;
    return fields;
}
} // namespace

CommandsModel::CommandsModel()
{
    FieldBinder bind(m_model);
    const ItemRecords commands{.shown = m_shown.commands, .records = m_commands, .each = {}};
    EachCommandsField(m_shown, m_shown, commands, bind);
    for (const std::string_view zone : CommandsZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& CommandsModel::Model()
{
    return m_model;
}

void CommandsModel::Fill(const CommandsView& view)
{
    FieldFiller fill(m_model);
    const ItemRecords commands{.shown = m_shown.commands, .records = m_commands, .each = {}};
    EachCommandsField(m_shown, FieldsOf(view), commands, fill);
}

Core::Expected<std::unique_ptr<CommandsWindows>, std::string> CommandsWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<CommandsWindows> windows(new CommandsWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), CommandsDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

CommandsWindows::CommandsWindows() = default;

CommandsWindows::~CommandsWindows() = default;

std::optional<CommandsPlace> CommandsWindows::Place(const CommandsView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(WindowZone);
    if (!window.has_value())
        return std::nullopt;
    CommandsPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    Kernel::CommandsLayout& layout = place.layout;
    layout.width = corner.width;
    layout.height = corner.height;
    if (const std::optional<Gui::GuiBox> close = m_layers->ZoneBox(CloseZone))
        layout.close = LayoutBoxOf(*close, place.x, place.y);
    for (std::size_t command = 1; command < Kernel::CommandButtonCount; ++command)
    {
        if (const std::optional<Gui::GuiBox> button = m_layers->ZoneBox(CommandZone, static_cast<int>(command)))
            layout.buttons[command] = LayoutBoxOf(*button, place.x, place.y);
    }
    return place;
}

void CommandsWindows::Show(const CommandsView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
}

void CommandsWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
