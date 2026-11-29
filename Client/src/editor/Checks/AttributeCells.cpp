#include "Checks/AttributeCells.h"

#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Document/DocumentState.h"
#include "Maps/WorldFolder.h"
#include "ServerData/ServerAttributesFile.h"
#include "ServerData/ServerMaps.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Checks
{
namespace
{
constexpr int Side = static_cast<int>(Data::Terrain::TerrainSide);
constexpr std::uint8_t Outside = 0x04;
constexpr std::size_t WidthByte = 1;
constexpr std::size_t HeightByte = 2;
constexpr int LargestMap = 255;

const Document::World* WorldOf(const Document::DocumentState& state, int number)
{
    const auto world = state.worlds.find(static_cast<std::uint8_t>(number));
    return world == state.worlds.end() ? nullptr : &world->second;
}

std::size_t CellOf(int x, int y)
{
    return static_cast<std::size_t>(y) * Data::Terrain::TerrainSide + static_cast<std::size_t>(x);
}
} // namespace

const ServerData::ServerAttributesFile* ServerAttributesOf(const Document::DocumentState& state, int map)
{
    const std::optional<std::uint8_t> number = ServerData::ServerAttributesNumber(map);
    const Document::World* world = number ? WorldOf(state, *number) : nullptr;
    return world == nullptr ? nullptr : world->serverAttributes.get();
}

const Data::Terrain::TerrainAttributesFile* ClientAttributesOf(const Document::DocumentState& state, int map)
{
    if (map < 0 || map > LargestMap)
    {
        return nullptr;
    }
    const std::uint16_t folder = Maps::WorldFolderNumber(static_cast<std::uint8_t>(map));
    const Document::World* world = folder <= LargestMap ? WorldOf(state, folder) : nullptr;
    return world == nullptr ? nullptr : world->attributes.get();
}

std::uint8_t ServerAttribute(const ServerData::ServerAttributesFile& attributes, int x, int y)
{
    const int width = std::to_integer<int>(attributes.header[WidthByte]);
    const int height = std::to_integer<int>(attributes.header[HeightByte]);
    if (x < 0 || y < 0 || x > width - 1 || y > height - 1)
    {
        return Outside;
    }
    return attributes.cells[CellOf(x, y)];
}

std::uint8_t ClientAttribute(const Data::Terrain::TerrainAttributesFile& attributes, int x, int y)
{
    if (x < 0 || y < 0 || x >= Side || y >= Side)
    {
        return Outside;
    }
    return attributes.cells[CellOf(x, y)];
}
} // namespace Client::Checks
