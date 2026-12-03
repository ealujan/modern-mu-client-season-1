#include "Terrain/TerrainAttributeNeighbours.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Terrain/WorldTerrain.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Client::Terrain
{
namespace
{
constexpr std::uint32_t AlphaBase = 0x07ccccc4;
constexpr std::uint32_t AlphaEnd =
    AlphaBase + static_cast<std::uint32_t>(sizeof(float) * Data::Terrain::TerrainCellCount);
constexpr std::uint32_t FrustumBase = 0x07d0ce9c;
constexpr std::uint32_t HeaderBase = 0x07d0ced8;
constexpr std::uint32_t HeaderEnd =
    HeaderBase + static_cast<std::uint32_t>(Data::Terrain::TerrainHeightsBitmapHeaderSize);
constexpr std::uint32_t TerrainPass = 0x07d0d31c;
constexpr std::uint32_t TableBase = 0x07d0d348;
static_assert(AlphaEnd == 0x07d0ccc4, "the alpha layer ends where 0x5f88fe compares");
static_assert(HeaderEnd == 0x07d0d310, "the header's 0x438 bytes");

// 0x5fc380: the WORD 0x5ac at 0x7d0ccca, 8.0f at 0x7d0ccd4 and 1.0f at 0x7d0cddc; the bytes that are not zero.
struct WrittenByte
{
    std::uint32_t address;
    std::uint8_t value;
};
constexpr std::array<WrittenByte, 5> ObjectBytes{
    {{0x07d0ccca, 0xac}, {0x07d0cccb, 0x05}, {0x07d0ccd7, 0x41}, {0x07d0cdde, 0x80}, {0x07d0cddf, 0x3f}}};
constexpr unsigned ByteBits = 8;
constexpr std::uint32_t ByteMask = 0xff;
// 0x7d0d31c holds 0 or 2.
constexpr std::uint16_t TerrainPassBit = 0x02;

Core::Expected<std::uint8_t, TerrainAttributeNeighbourError> ByteAt(const TerrainAttributeNeighbours& neighbours,
                                                                    std::uint32_t address)
{
    if (address < AlphaBase || address >= TableBase)
        return Core::Unexpected(TerrainAttributeNeighbourError::Unrepresented);
    if (address < AlphaEnd)
    {
        if (neighbours.mappingAlpha == nullptr)
            return Core::Unexpected(TerrainAttributeNeighbourError::MissingData);
        const std::uint32_t offset = address - AlphaBase;
        const auto bits = std::bit_cast<std::uint32_t>((*neighbours.mappingAlpha)[offset / sizeof(float)]);
        return static_cast<std::uint8_t>((bits >> (ByteBits * (offset % sizeof(float)))) & ByteMask);
    }
    if (address < FrustumBase)
    {
        const auto written = std::ranges::find(ObjectBytes, address, &WrittenByte::address);
        return written != ObjectBytes.end() ? written->value : std::uint8_t{0};
    }
    if (address < HeaderBase)
        return Core::Unexpected(TerrainAttributeNeighbourError::Frustum);
    if (address < HeaderEnd)
    {
        if (neighbours.heightsHeader == nullptr)
            return Core::Unexpected(TerrainAttributeNeighbourError::MissingData);
        return std::to_integer<std::uint8_t>((*neighbours.heightsHeader)[address - HeaderBase]);
    }
    return std::uint8_t{0};
}
} // namespace

TerrainAttributeNeighbours TerrainAttributeNeighboursOf(const WorldTerrain& terrain)
{
    return {.heightsHeader = terrain.heights ? &terrain.heights->bitmapHeader : nullptr,
            .mappingAlpha = terrain.mapping ? &terrain.mapping->alpha : nullptr};
}

std::string_view TextOf(TerrainAttributeNeighbourError error)
{
    switch (error)
    {
    case TerrainAttributeNeighbourError::MissingData:
        return "faltan la cabecera de las alturas (0x7d0ced8) o la capa alfa (0x7ccccc4)";
    case TerrainAttributeNeighbourError::Frustum:
        return "son las esquinas del frustum del último cuadro dibujado (0x7d0ce9c)";
    case TerrainAttributeNeighbourError::TerrainPass:
        return "es el bit 0x02 de la pasada del terreno (0x7d0d31c)";
    case TerrainAttributeNeighbourError::Unrepresented:
        break;
    }
    return "son variables que MuRet no representa";
}

Core::Expected<std::uint16_t, TerrainAttributeNeighbourError>
TerrainAttributeNeighbourAt(const TerrainAttributeNeighbours& neighbours, std::uint32_t address, std::uint16_t tested)
{
    const std::uint32_t passOffset = TerrainPass - address;
    if (passOffset < sizeof(std::uint16_t) && (tested & (TerrainPassBit << (ByteBits * passOffset))) != 0)
        return Core::Unexpected(TerrainAttributeNeighbourError::TerrainPass);
    const auto low = ByteAt(neighbours, address);
    if (!low.HasValue())
        return Core::Unexpected(low.Error());
    const auto high = ByteAt(neighbours, address + 1);
    if (!high.HasValue())
        return Core::Unexpected(high.Error());
    return static_cast<std::uint16_t>(low.Value() | (high.Value() << ByteBits));
}
} // namespace Client::Terrain
