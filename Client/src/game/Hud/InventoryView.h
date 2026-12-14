#pragma once

#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The inventory window and its numbers as plain data (interface step 6): what the HUD's stages 18 and 28 read of the
// game, in their order and with their rand(), for the inventory's documents to show. Texts in UTF-8, as the game
// composes them; an item's colour is a kind (Ui::ItemMark), the zen's too.
namespace Client::Hud
{
struct InventoryHelp
{
    bool shown = false;
    std::string text;
};

struct InventoryCell
{
    // InventoryBox2 with an item (any of its cells), Item_box without.
    bool filled = false;
    // The kind in effect when DrawTheGridBoxes draws it: its own, or the previous one's when its warning has no kind.
    Ui::ItemMark mark{};
};

// A number over an item in the grid.
struct InventoryCount
{
    int column = 0;
    int row = 0;
    // A potion's durability, or a bundle's (level × 5 + 5) × 2.
    int value = 0;
    // A bundle: 7 × 8 at +14, else 9 × 10 at +13.
    bool bundle = false;
};

struct InventoryView
{
    // 18: the character or the party open (the window at 260 in season1, at 450 otherwise).
    bool neighborOpen = false;
    // By slot, as the drawing's order leaves them (the kind in effect carries from one slot to the next).
    std::array<Ui::ItemMark, Kernel::OwnEquipmentSlotCount> equipment{};
    // Not for a Magic Gladiator.
    bool helmetShown = true;
    std::array<InventoryCell, Kernel::InventoryCellCount> cells{};
    // UTF-8; the amount as "%d,%03d" and so on.
    std::string title;
    std::string zenLabel;
    std::string zenAmount;
    Ui::ZenKind zenKind{};
    bool closeShown = false;
    bool repairShown = false;
    bool repairOn = false;
    bool shopShown = false;
    bool shopOpen = false;
    // Filled once the window has its place (the hover depends on where it stands this frame).
    InventoryHelp closeHelp;
    InventoryHelp repairHelp;
    InventoryHelp shopHelp;
    // "[Set]" in UTF-8, lit with some set option.
    // Filled after the helps (FillTheHelpsAndTheSet), so `place` sees it empty: the set label's text and its lit state
    // are the last reads of stage 18, because their DC writes ({white, 0x64} and the bold font) are the last writes.
    std::string setLabel;
    bool setLit = false;
    // 28: the corner the frame holds plus the grid's place (another window may have overwritten the corner).
    float gridLeft = 0.0f;
    float gridTop = 0.0f;
    std::vector<InventoryCount> counts;
};

enum class InventoryLayer : std::uint8_t
{
    // 18: inventario.rml
    Window,
    // 28, before the other grids' numbers: inventario-numeros.rml
    Numbers,
};

struct InventoryPlace
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    Kernel::InventoryLayout layout;
};

// What the HUD asks of the inventory's documents. Without them (nullptr in ModuleStates, or no place), the corner is
// today's (450, or 260 with a neighbor) and the layout the default.
struct InventoryPorts
{
    // The window laid out with `view` (no helps yet): its corner and its places.
    std::function<std::optional<InventoryPlace>(const InventoryView& view)> place;
    // The layer's part of the view, at its point of the frame.
    std::function<void(InventoryLayer layer, const InventoryView& view)> show;
};
} // namespace Client::Hud
