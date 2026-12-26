#include "Ui/GridCells.h"

#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Ui/ItemMarks.h"

#include <span>
#include <vector>

namespace Client::Ui
{
std::vector<GridCell> GridCellsOf(std::span<const Kernel::ItemState> cells, ItemMark& inEffect)
{
    std::vector<GridCell> shown;
    shown.reserve(cells.size());
    for (const Kernel::ItemState& item : cells)
    {
        inEffect = ItemMarkOf(item, inEffect);
        shown.push_back(GridCell{.filled = item.id != Kernel::EmptyOwnItemId, .mark = inEffect});
    }
    return shown;
}
} // namespace Client::Ui
