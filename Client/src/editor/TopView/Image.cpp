#include "TopView/Image.h"

#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Document/DocumentState.h"
#include "Pathfinding/TerrainWalls.h"
#include "ServerData/ServerAttributesFile.h"
#include "Terrain/TerrainCells.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace Client::TopView
{
namespace
{
using Data::Terrain::CellIndex;

constexpr int Side = static_cast<int>(Data::Terrain::TerrainSide);
constexpr std::uint8_t Opaque = std::numeric_limits<std::uint8_t>::max();
constexpr std::size_t Channels = 4;

std::size_t Index(int x, int y)
{
    return CellIndex(static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y));
}

Rgb Gray(std::uint8_t value)
{
    return {value, value, value};
}

Rgb Checker(int x, int y)
{
    constexpr int SquareSide = 8;
    return (x / SquareSide + y / SquareSide) % 2 == 0 ? Rgb{255, 0, 255} : Rgb{};
}

std::uint8_t ShadedHeight(const Data::Terrain::TerrainHeightsFile* heights, int x, int y)
{
    if (heights == nullptr)
    {
        return 0;
    }
    const int left = heights->heights[Index(std::max(x - 1, 0), y)];
    const int right = heights->heights[Index(std::min(x + 1, Side - 1), y)];
    const int above = heights->heights[Index(x, std::max(y - 1, 0))];
    const int below = heights->heights[Index(x, std::min(y + 1, Side - 1))];
    const int shade = heights->heights[Index(x, y)] + (left - right) + (above - below);
    return static_cast<std::uint8_t>(std::clamp(shade, 0, static_cast<int>(Opaque)));
}

std::uint8_t Mix(std::uint8_t first, std::uint8_t second, std::uint8_t alpha)
{
    return static_cast<std::uint8_t>((first * (Opaque - alpha) + second * alpha) / Opaque);
}

Rgb TileColor(const Data::Terrain::TerrainMappingFile& mapping, std::size_t index,
              const std::array<Rgb, 256>& tileColors)
{
    const Rgb first = tileColors[mapping.layer1[index]];
    const Rgb second = tileColors[mapping.layer2[index]];
    const std::uint8_t alpha = mapping.alpha[index];
    return {Mix(first.r, second.r, alpha), Mix(first.g, second.g, alpha), Mix(first.b, second.b, alpha)};
}

Rgb AttributeColor(std::uint8_t attribute, const Data::Terrain::TerrainHeightsFile* heights, int x, int y)
{
    if ((attribute & Pathfinding::BlockedWallBit) != 0)
    {
        return {200, 40, 40};
    }
    if ((attribute & Terrain::HiddenCellBit) != 0)
    {
        return {20, 20, 20};
    }
    if ((attribute & Pathfinding::SafeZoneWallBit) != 0)
    {
        return {40, 160, 70};
    }
    return Gray(static_cast<std::uint8_t>(ShadedHeight(heights, x, y) / 2));
}

Rgb ColorAt(const Document::World& world, ViewMode mode, const std::array<Rgb, 256>& tileColors, int x, int y)
{
    const std::size_t index = Index(x, y);
    switch (mode)
    {
    case ViewMode::Heights:
        return world.heights ? Gray(ShadedHeight(world.heights.get(), x, y)) : Checker(x, y);
    case ViewMode::Tiles:
        return world.mapping ? TileColor(*world.mapping, index, tileColors) : Checker(x, y);
    case ViewMode::Attributes:
        return world.attributes ? AttributeColor(world.attributes->cells[index], world.heights.get(), x, y)
                                : Checker(x, y);
    case ViewMode::ServerAttributes:
        return world.serverAttributes ? AttributeColor(world.serverAttributes->cells[index], world.heights.get(), x, y)
                                      : Checker(x, y);
    }
    return Checker(x, y);
}
} // namespace

RgbaImage WorldImage(const Document::World& world, ViewMode mode, const std::array<Rgb, 256>& tileColors)
{
    RgbaImage image{.width = Side, .height = Side, .pixels = {}};
    image.pixels.reserve(Data::Terrain::TerrainCellCount * Channels);
    for (int y = 0; y < Side; ++y)
    {
        for (int x = 0; x < Side; ++x)
        {
            const Rgb color = ColorAt(world, mode, tileColors, x, y);
            image.pixels.push_back(color.r);
            image.pixels.push_back(color.g);
            image.pixels.push_back(color.b);
            image.pixels.push_back(Opaque);
        }
    }
    return image;
}
} // namespace Client::TopView
