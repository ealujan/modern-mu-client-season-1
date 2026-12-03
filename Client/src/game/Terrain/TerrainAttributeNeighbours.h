#pragma once

#include "Core/Expected.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "GameApi.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// What the original's memory holds just before its attribute table (0x7d0d348). 0x5f8290 and 0x5f82c0 index the table
// without a mask, so a cell outside the map reads it (Q-C425, Q-C1837). Going down from the table:
//   0x7d0d310..0x7d0d347  .bss nobody writes, around 0x7d0d31c: 0 after a terrain pick (0x59de06), 2 after a grass pass
//   0x7d0ced8..0x7d0d30f  the BMP header of the loaded TerrainHeight.OZB (0x5f9212)
//   0x7d0ce9c..0x7d0ced7  the five corners of the last drawn frame's frustum (0x5fbb00): not represented
//   0x7d0ccc4..0x7d0ce9b  .bss and an object nobody draws: 0x5fc380 writes its type 0x5ac, 8.0f and 1.0f
//   0x7ccccc4..0x7d0ccc3  the .map's alpha layer (0x5f890c)
// After the table (0x7d2d348) come variables of the interface and the frame: not represented either.
namespace Client::Terrain
{
struct WorldTerrain;

struct TerrainAttributeNeighbours
{
    const std::array<std::byte, Data::Terrain::TerrainHeightsBitmapHeaderSize>* heightsHeader = nullptr;
    const Data::Terrain::TerrainLayer<float>* mappingAlpha = nullptr;
};

[[nodiscard]] GAME_API TerrainAttributeNeighbours TerrainAttributeNeighboursOf(const WorldTerrain& terrain);

enum class TerrainAttributeNeighbourError
{
    // The address belongs to a file the caller did not give.
    MissingData,
    // 0x7d0ce9c..0x7d0ced7.
    Frustum,
    // Bit 0x02 of 0x7d0d31c.
    TerrainPass,
    // After the table or below the alpha layer.
    Unrepresented,
};

// For the message of whoever stops on the error.
[[nodiscard]] GAME_API std::string_view TextOf(TerrainAttributeNeighbourError error);

// The WORD at `address`, outside the table, of which the caller looks at the bits `tested`.
[[nodiscard]] GAME_API Core::Expected<std::uint16_t, TerrainAttributeNeighbourError>
TerrainAttributeNeighbourAt(const TerrainAttributeNeighbours& neighbours, std::uint32_t address, std::uint16_t tested);
} // namespace Client::Terrain
