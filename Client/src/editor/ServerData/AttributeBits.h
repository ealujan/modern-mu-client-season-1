#pragma once

#include "Pathfinding/TerrainWalls.h"
#include "Terrain/TerrainCells.h"

#include <cstdint>

// The bits of a cell both copies read the same way: the safe zone and the two kinds of blocked cell (decision 6 of the
// world editor's stage 2 plan). The GameServer loads its copy in AttrLoad (0x4455f0) and its path finder blocks on any
// value above 1 (PATH.h), so a stroke writes only these bits to it.
namespace Client::ServerData
{
inline constexpr std::uint8_t SharedAttributeBits =
    static_cast<std::uint8_t>(Pathfinding::SafeZoneWallBit | Pathfinding::BlockedWallBit | Terrain::HiddenCellBit);
static_assert(SharedAttributeBits == 0x0D);

// The server's cell after a stroke that sets `set` and clears `clear`: only their shared bits, every other bit as
// it was.
[[nodiscard]] constexpr std::uint8_t ServerCellAfterStroke(std::uint8_t serverCell, std::uint8_t set,
                                                           std::uint8_t clear) noexcept
{
    const auto cleared = static_cast<std::uint8_t>(serverCell & ~(clear & SharedAttributeBits));
    return static_cast<std::uint8_t>(cleared | (set & SharedAttributeBits));
}
} // namespace Client::ServerData
