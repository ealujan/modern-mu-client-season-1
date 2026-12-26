#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The warehouse's season1 document (interface step 6, shop family): baul.rml (stage 18), bound to one model "vault"
// that holds an Npc::VaultView. It takes no input: the game keeps every press, and reads the window's places back from
// its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view VaultModelName = "vault";
inline constexpr std::array<std::string_view, 1> VaultDocuments{"baul"};
// The contract's word on the warehouse's zones, printed into contracts.md with its section.
inline constexpr std::string_view VaultContractNotes =
    "- `window` is the window's corner and size; `grid` (8 x 15 cells) and the buttons `deposit`, `withdraw` and "
    "`lock`\n"
    "  count from it. A document without a zone keeps the original's box.\n"
    "- The cross that closes the warehouse is the inventory's (`npcClose`).\n"
    "- `zenKind` is `poco` (under 100,000), `cien-mil`, `millon` or `diez-millones` (from 10,000,000).";

// What the document shows: an Npc::VaultView with its kinds as words.
struct VaultFields
{
    std::vector<GridCellFields> cells;
    std::string title;
    bool locked = false;
    std::string zenLabel;
    std::string zen;
    std::string zenKind;
    std::string feeLabel;
    std::string fee;
    bool depositPressed = false;
    Ui::HelpView depositHelp;
    bool withdrawPressed = false;
    Ui::HelpView withdrawHelp;
    bool lockPressed = false;
    Ui::HelpView lockHelp;
    bool keypadOpen = false;
};

// The model "vault": each field of an Npc::VaultView under its name, a button's joined in camel case (deposit.pressed
// is depositPressed, deposit.help.shown is depositHelpShown). Marks and the zen's kind are words (KindOf); cells are
// records (item.filled, item.mark). Its zones are window, grid, deposit, withdraw and lock.
class GAME_API VaultModel
{
public:
    VaultModel();
    // The model keeps pointers to its own variables.
    VaultModel(const VaultModel&) = delete;
    VaultModel& operator=(const VaultModel&) = delete;
    VaultModel(VaultModel&&) = delete;
    VaultModel& operator=(VaultModel&&) = delete;
    ~VaultModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Npc::VaultView& view);

private:
    Gui::GuiModel m_model{std::string(VaultModelName)};
    // What the document shows.
    VaultFields m_shown;
    std::vector<Gui::GuiRecord> m_cells;
};

class GAME_API VaultWindows
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "vault". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<VaultWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~VaultWindows();
    VaultWindows(const VaultWindows&) = delete;
    VaultWindows& operator=(const VaultWindows&) = delete;
    VaultWindows(VaultWindows&&) = delete;
    VaultWindows& operator=(VaultWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the places its zones give: the window where it stands, the others
    // from its corner, and the original's box for a zone the document lacks or hides.
    [[nodiscard]] Kernel::VaultLayout Show(const Npc::VaultView& view, const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    VaultWindows();

    // Before the layers, which read it.
    VaultModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
