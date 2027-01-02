#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ModelDocuments.h"
#include "Hud/CommandsView.h"
#include "Render/CanvasTransform.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The commands window's season1 document (interface step 6, family 4a): comandos.rml (stage 18), bound to a model
// "commands" that holds a Hud::CommandsView. The document takes no input: the game keeps every press, and reads the
// window's corner and its places back from their zones (Place).
namespace Client::GameGui
{
inline constexpr std::string_view CommandsModelName = "commands";
inline constexpr std::array<std::string_view, 1> CommandsDocuments{"comandos"};

// A command as the document reads it (`item.command` 1 to 11, `item.text`, `item.kind`, `item.chosen`, `item.checked`).
// The kind of its name is `normal`, `elegido` (the chosen command), `encima` (the mouse over its button) or `apretado`
// (one of those with the click pending); the chosen command's button is grey.
struct CommandsItemFields
{
    int command = 0;
    std::string text;
    std::string kind;
    bool chosen = false;
    bool checked = false;

    friend bool operator==(const CommandsItemFields&, const CommandsItemFields&) = default;
};

struct CommandsFields
{
    std::string title;
    std::vector<CommandsItemFields> commands;
    bool closeHelpShown = false;
    std::string closeHelpText;
    std::string chosenName;
    bool cardShown = false;
    float cardLeft = 0.0f;
    float cardTop = 0.0f;
    std::string cardName;
    std::string cardKind;
    bool noticeShown = false;
    std::string notice;
};

// The model "commands": each field of a Hud::CommandsView under its name (closeHelp.shown is closeHelpShown, card.left
// is cardLeft), and the commands as a list of records (item.command, item.text, item.kind, item.chosen, item.checked),
// whose card place is exact. Its zones are the window's places the game asks about (contracts.md).
class GAME_API CommandsModel : public FieldsModel
{
public:
    CommandsModel();

    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Hud::CommandsView& view);

private:
    // What the document shows.
    CommandsFields m_shown;
    std::vector<Gui::GuiRecord> m_commands;
};

class GAME_API CommandsWindows : public OneDocument<CommandsModel>
{
public:
    // The skin's commands document (season1's where it lacks one) bound to the model "commands". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<CommandsWindows>, std::string> Open(Gui::GuiHost& host);

    // The window's fields from `view` (its title and buttons: the names, the card and the notice come after) laid out
    // on `canvas`: the corner from the zone `commands`, the layout from the others (the original's box for a zone it
    // lacks or hides). None without the zone `commands`.
    [[nodiscard]] std::optional<Hud::CommandsPlace> Place(const Hud::CommandsView& view,
                                                          const Render::CanvasTransform& canvas);
    // The fields from `view` (Changed for what differs), the document laid out on `canvas` and updated: its zones
    // answer from now on.
    void Show(const Hud::CommandsView& view, const Render::CanvasTransform& canvas);

private:
    CommandsWindows() = default;
};
} // namespace Client::GameGui
