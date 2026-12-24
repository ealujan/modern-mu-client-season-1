#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/InventoryView.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The inventory's season1 documents (interface step 6): inventario.rml (stage 18, the window) and
// inventario-numeros.rml (stage 28, the numbers over its items), bound to one model "inventory" that holds a
// Hud::InventoryView. The documents take no input: the game keeps every press, and reads the window's corner and its
// places back from their zones (Place).
namespace Client::GameGui
{
inline constexpr std::string_view InventoryModelName = "inventory";
// The inventory's windows, one for each Hud::InventoryLayer in its order.
inline constexpr std::array<std::string_view, 2> InventoryDocuments{"inventario", "inventario-numeros"};
// The contract's word on the inventory's zones, printed into contracts.md with its section.
inline constexpr std::string_view InventoryContractNotes =
    "- The close button takes its click in `close`. With an NPC's window open (the shop, the warehouse, the chaos box "
    "or an\n"
    "  event's) it takes it in `npcClose`, which season1 has because the original's is 5 to the right of the button. A "
    "skin\n"
    "  without `npcClose` takes it in `close` always. A skin copied from season1 that moves `close` must delete "
    "`npcClose`\n"
    "  (or move it too).";

// The kind a document reads in `data-attr-mark`: the word a skin colours in its RCSS (`[mark=rechazada] { mu-tint: ...
// }`). normal, gris, encima, rechazada, joya, gastada, muy-gastada, casi-rota and rota.
[[nodiscard]] GAME_API std::string_view KindOf(Ui::ItemMark mark);
// The zen's kind: poco, cien-mil, millon or diez-millones.
[[nodiscard]] GAME_API std::string_view KindOf(Ui::ZenKind kind);

// What the documents show, a window's fields as the documents read them: kinds are words.
struct InventoryCellFields
{
    bool filled = false;
    std::string mark;

    friend bool operator==(const InventoryCellFields&, const InventoryCellFields&) = default;
};

struct InventoryCountFields
{
    int column = 0;
    int row = 0;
    int value = 0;
    bool bundle = false;

    friend bool operator==(const InventoryCountFields&, const InventoryCountFields&) = default;
};

struct InventoryFields
{
    bool neighborOpen = false;
    std::array<std::string, Kernel::OwnEquipmentSlotCount> equipment{};
    bool helmetShown = true;
    std::vector<InventoryCellFields> cells;
    std::string title;
    std::string zenLabel;
    std::string zenAmount;
    std::string zenKind;
    bool closeShown = false;
    bool repairShown = false;
    bool repairOn = false;
    bool shopShown = false;
    bool shopOpen = false;
    Hud::InventoryHelp closeHelp;
    Hud::InventoryHelp repairHelp;
    Hud::InventoryHelp shopHelp;
    std::string setLabel;
    bool setLit = false;
    float gridLeft = 0.0f;
    float gridTop = 0.0f;
    std::vector<InventoryCountFields> counts;
};

// The model "inventory": each field of a Hud::InventoryView under its name, a member's member joined in camel case
// (closeHelp.shown is closeHelpShown) and equipment[i] as equipment<i>. Marks and the zen's kind are words (KindOf);
// cells and counts are lists of records (item.filled, item.mark; item.column, item.row, item.value, item.bundle) and
// gridLeft and gridTop are exact floats. Its zones are the window's places the game asks about (contracts.md).
class GAME_API InventoryModel
{
public:
    InventoryModel();
    // The model keeps pointers to its own variables.
    InventoryModel(const InventoryModel&) = delete;
    InventoryModel& operator=(const InventoryModel&) = delete;
    InventoryModel(InventoryModel&&) = delete;
    InventoryModel& operator=(InventoryModel&&) = delete;
    ~InventoryModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `view`, each that differs from what the documents show marked Changed. With
    // `withHelps` false, the window's but its helps.
    void Fill(Hud::InventoryLayer layer, const Hud::InventoryView& view, bool withHelps = true);

private:
    Gui::GuiModel m_model{std::string(InventoryModelName)};
    // What the documents show.
    InventoryFields m_shown;
    std::vector<Gui::GuiRecord> m_cells;
    std::vector<Gui::GuiRecord> m_counts;
};

class GAME_API InventoryWindows
{
public:
    // The two inventory documents of one skin (DocumentLayers::Open) bound to one model "inventory". `host`
    // outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<InventoryWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~InventoryWindows();
    InventoryWindows(const InventoryWindows&) = delete;
    InventoryWindows& operator=(const InventoryWindows&) = delete;
    InventoryWindows(InventoryWindows&&) = delete;
    InventoryWindows& operator=(InventoryWindows&&) = delete;

    // The window's fields but the helps from `view`, laid out on `canvas`: the corner from the zone `inventory`, the
    // layout from the others (the original's box for a zone it lacks or hides). None without the zone `inventory`.
    [[nodiscard]] std::optional<Hud::InventoryPlace> Place(const Hud::InventoryView& view,
                                                           const Render::CanvasTransform& canvas);
    // The layer's fields from `view` (Changed for what differs), the layer's document laid out on `canvas` and
    // updated: its zones answer from now on.
    void Show(Hud::InventoryLayer layer, const Hud::InventoryView& view, const Render::CanvasTransform& canvas);
    // The layer's window, as last shown, into `list`.
    void Draw(Hud::InventoryLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    InventoryWindows();

    // Before the layers, which read it.
    InventoryModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
