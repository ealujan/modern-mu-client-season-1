#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

namespace Client::Ui
{
namespace
{
Kernel::ItemState Cell(std::uint16_t id, std::uint8_t warning)
{
    Kernel::ItemState item;
    item.id = id;
    item.warning = warning;
    return item;
}

constexpr std::uint16_t Sword = 0x0001;

TEST(GridCellsTest, EachWarningHasItsMark)
{
    const std::array<Kernel::ItemState, 4> cells{Cell(Kernel::EmptyOwnItemId, 0), Cell(Sword, 1), Cell(Sword, 3),
                                                 Cell(Sword, 8)};
    ItemMark inEffect = ItemMark::Normal;

    const std::vector<GridCell> shown = GridCellsOf(cells, inEffect);

    const std::vector<GridCell> expected{
        {false, ItemMark::Normal}, {true, ItemMark::Grey}, {true, ItemMark::Refused}, {true, ItemMark::Broken}};
    EXPECT_EQ(shown, expected);
}

TEST(GridCellsTest, AnUnknownWarningKeepsTheMarkInEffect)
{
    const std::array<Kernel::ItemState, 3> cells{Cell(Sword, 50), Cell(Sword, 4), Cell(Sword, 200)};
    ItemMark inEffect = ItemMark::Worn;

    const std::vector<GridCell> shown = GridCellsOf(cells, inEffect);

    const std::vector<GridCell> expected{{true, ItemMark::Worn}, {true, ItemMark::Jewel}, {true, ItemMark::Jewel}};
    EXPECT_EQ(shown, expected);
}

TEST(GridCellsTest, TheMarkInEffectComesOut)
{
    const std::array<Kernel::ItemState, 2> cells{Cell(Sword, 2), Cell(Sword, 60)};
    ItemMark inEffect = ItemMark::Normal;

    static_cast<void>(GridCellsOf(cells, inEffect));

    EXPECT_EQ(inEffect, ItemMark::Over);
}
} // namespace
} // namespace Client::Ui
