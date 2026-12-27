#include "Ui/GridCells.h"

#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Math/X87.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/ItemMarks.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Ui
{
namespace
{
constexpr std::size_t ViewColumns = 8;
} // namespace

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

void DrawTheCellsOfAView(Render::SpriteBatch& sprites, std::span<const GridCell> cells, float x, float y)
{
    for (std::size_t at = 0; at < cells.size(); ++at)
    {
        const GridCell& cell = cells[at];
        const float left = Math::F32(static_cast<double>(static_cast<float>((at % ViewColumns) * 20)) + x);
        const float top = Math::F32(static_cast<double>(static_cast<float>((at / ViewColumns) * 20)) + y);
        sprites.SetColor(ItemMarkColor(cell.mark));
        if (cell.filled)
            WindowDrawing::Quad(sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
        else
            WindowDrawing::Quad(sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
    }
}
} // namespace Client::Ui
