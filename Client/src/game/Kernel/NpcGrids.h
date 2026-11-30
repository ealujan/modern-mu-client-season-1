#pragma once

#include "Kernel/ItemState.h"

#include <array>
#include <cstddef>
#include <cstdint>

// The NPC windows' grids (CL9 milestone 6), which the inventory's moves, the tooltips, the selection and the windows'
// modules read: the shop and the warehouse share the grid at 0x78a7070, the chaos box has its own at 0x7d2d380 and the
// pet trainer's is at 0x723c80. The items are emptied on entering selection (0x5bbe10), keeping their other bytes.
// Contract: Client/docs/research/04-protocolo.md, "Las ventanas de los NPC".
namespace Client::Kernel
{
// 0x78a7070..0x78a926c: 120 cells of 0x48 bytes, 8 per row (0x5bc150 and the return of 0x657ab0(0x40)).
inline constexpr std::size_t NpcGridCellCount = 120;
// 0x7d2d380..0x7d2dcbc: 32 cells, 8 per row and 4 rows (0x4c5f60 and 0x4da280 fill it with 0x5bc740(.., 8, 4, ..)).
inline constexpr std::size_t ChaosBoxCellCount = 32;
inline constexpr std::int32_t NpcGridColumns = 8;
inline constexpr std::int32_t ChaosBoxRows = 4;
// 0x723c80..0x724580: the pet trainer's box, 32 cells of 0x48 bytes, 8 per row and 4 rows (0x44ad10, 0x44ad40 and
// 0x44d6c4 walk it with 8 and 4).
inline constexpr std::size_t TrainerBoxCellCount = 32;

// 0x449c40: the trainer box empty, the type at 0xffff and +0x3c at 0. Entering selection (0x5bbe10, 0x5bc0db) and
// opening the trainer (0x449940) leave it so: MuRet starts like that, because there is no game without going through
// selection first (*static*).
[[nodiscard]] constexpr std::array<ItemState, TrainerBoxCellCount> EmptyTrainerBox()
{
    std::array<ItemState, TrainerBoxCellCount> cells{};
    for (ItemState& cell : cells)
    {
        cell.id = 0xffff;
        cell.occupied = 0;
    }
    return cells;
}

struct NpcGrids
{
    // 0x78a7070: the grid of the NPC shop and the warehouse.
    std::array<ItemState, NpcGridCellCount> grid{};
    // 0x7d2d380: the chaos box grid.
    std::array<ItemState, ChaosBoxCellCount> chaosBox{};
    // 0x7d2dc80: the mix state. 1 requests it (0x5d9362), 2 leaves it ready (0x4c5f60 and 0x4da280) and 0 turns it off
    // (opening the box, 0x65ac28, and the 86 with 2 or 0xb).
    std::int32_t chaosMixState = 0;
    // 0x723c80: the trainer box (PetTrainer/PetTrainer.h). The 31 with grid 5 (0x4c5fde), the 86 with 100 (0x4da373)
    // and the 24 with 5 (0x4d1d55) fill it; 0x44ad40 draws it and its items are picked up with 0x44ad10 and dropped
    // with 0x44aca9 (CursorGrid::TrainerBox).
    std::array<ItemState, TrainerBoxCellCount> trainerBox = EmptyTrainerBox();
};
} // namespace Client::Kernel
