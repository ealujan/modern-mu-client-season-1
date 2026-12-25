#pragma once

#include "GameApi.h"
#include "Kernel/ItemState.h"
#include "Ui/ItemMarks.h"

#include <span>
#include <vector>

// A grid's cells as data, for the documents that draw them (interface step 6).
namespace Client::Ui
{
struct GridCell
{
    // InventoryBox2 with an item (any of its cells), Item_box without.
    bool filled = false;
    // The kind in effect when DrawTheGridBoxes draws it: its own, or the previous one's when its warning has no kind.
    ItemMark mark{};

    friend bool operator==(const GridCell&, const GridCell&) = default;
};

// The cells as WindowDrawing::DrawTheGridBoxes draws them, by rows. `inEffect` is the mark whose colour is set before
// the first cell, and comes back as the one after the last (the trade's second grid starts from the first's).
[[nodiscard]] GAME_API std::vector<GridCell> GridCellsOf(std::span<const Kernel::ItemState> cells, ItemMark& inEffect);
} // namespace Client::Ui
