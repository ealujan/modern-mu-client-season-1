#pragma once

#include "Data/Terrain/TerrainAttributesFile.h"
#include "Document/DocumentState.h"
#include "Pathfinding/TerrainWalls.h"
#include "ServerData/AttributeBits.h"
#include "ServerData/ServerAttributesFile.h"
#include "Terrain/TerrainCells.h"

#include <cstdint>

// The cells the checks read, as each side reads them.
namespace Client::Checks
{
// The bits that block a spawn (GetPosition, 0x40cbb0) and a gate's landing (GetGate, 0x491500): the safe zone
// only blocks spawns.
inline constexpr std::uint8_t SpawnBlockedBits = ServerData::SharedAttributeBits;
inline constexpr auto LandingBlockedBits =
    static_cast<std::uint8_t>(Pathfinding::BlockedWallBit | Terrain::HiddenCellBit);

// The server's copy of `map`'s attributes, or null when the server loads none or the install lacks the file.
[[nodiscard]] const ServerData::ServerAttributesFile* ServerAttributesOf(const Document::DocumentState& state, int map);
// The client's copy of `map`'s attributes, from its world folder, or null.
[[nodiscard]] const Data::Terrain::TerrainAttributesFile* ClientAttributesOf(const Document::DocumentState& state,
                                                                             int map);

// GetAttr (0x4457f0): 4 outside the width and height of the file's header.
[[nodiscard]] std::uint8_t ServerAttribute(const ServerData::ServerAttributesFile& attributes, int x, int y);
// The byte the game reads, 4 outside the grid.
[[nodiscard]] std::uint8_t ClientAttribute(const Data::Terrain::TerrainAttributesFile& attributes, int x, int y);
} // namespace Client::Checks
