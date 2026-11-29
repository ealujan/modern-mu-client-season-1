#include "TopView/Image.h"

#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Document/DocumentState.h"
#include "Pathfinding/TerrainWalls.h"
#include "ServerData/ServerAttributesFile.h"
#include "Terrain/TerrainCells.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Data::Terrain::TerrainAttributesFile;
using Client::Data::Terrain::TerrainHeightsFile;
using Client::Data::Terrain::TerrainMappingFile;
using Client::Document::World;
using Client::Pathfinding::BlockedWallBit;
using Client::Pathfinding::SafeZoneWallBit;
using Client::ServerData::ServerAttributesFile;
using Client::Terrain::HiddenCellBit;
using Client::TopView::Rgb;
using Client::TopView::RgbaImage;
using Client::TopView::ViewMode;
using Client::TopView::WorldImage;

using Rgba = std::array<std::uint8_t, 4>;
constexpr std::uint8_t Opaque = 255;

World FlatWorld()
{
    World world;
    world.heights = std::make_unique<TerrainHeightsFile>();
    world.heights->heights.fill(100);
    return world;
}

Rgba Pixel(const RgbaImage& image, std::size_t x, std::size_t y)
{
    const std::size_t offset = (y * static_cast<std::size_t>(image.width) + x) * Rgba{}.size();
    return {image.pixels.at(offset), image.pixels.at(offset + 1), image.pixels.at(offset + 2),
            image.pixels.at(offset + 3)};
}

TEST(TopViewImageTest, AFlatWorldIsItsHeight)
{
    const RgbaImage image = WorldImage(FlatWorld(), ViewMode::Heights, {});

    EXPECT_EQ(image.width, 256);
    EXPECT_EQ(image.height, 256);
    EXPECT_EQ(image.pixels.size(), 256U * 256U * 4U);
    EXPECT_EQ(Pixel(image, 0, 0), (Rgba{100, 100, 100, Opaque}));
    EXPECT_EQ(Pixel(image, 255, 255), (Rgba{100, 100, 100, Opaque}));
}

TEST(TopViewImageTest, AStepShadesItsSides)
{
    World world = FlatWorld();
    world.heights->heights[CellIndex(2, 0)] = 130;
    world.heights->heights[CellIndex(2, 1)] = 140;

    const RgbaImage image = WorldImage(world, ViewMode::Heights, {});

    EXPECT_EQ(Pixel(image, 1, 0), (Rgba{70, 70, 70, Opaque}));
    EXPECT_EQ(Pixel(image, 2, 0), (Rgba{120, 120, 120, Opaque}));
    EXPECT_EQ(Pixel(image, 3, 0), (Rgba{130, 130, 130, Opaque}));
}

TEST(TopViewImageTest, TilesBlendByAlpha)
{
    World world;
    world.mapping = std::make_unique<TerrainMappingFile>();
    world.mapping->layer1.fill(1);
    world.mapping->layer2.fill(2);
    world.mapping->alpha[CellIndex(1, 0)] = 128;
    world.mapping->alpha[CellIndex(2, 0)] = 255;
    std::array<Rgb, 256> colors{};
    colors[1] = {200, 0, 20};
    colors[2] = {0, 200, 20};

    const RgbaImage image = WorldImage(world, ViewMode::Tiles, colors);

    EXPECT_EQ(Pixel(image, 0, 0), (Rgba{200, 0, 20, Opaque}));
    EXPECT_EQ(Pixel(image, 1, 0), (Rgba{99, 100, 20, Opaque}));
    EXPECT_EQ(Pixel(image, 2, 0), (Rgba{0, 200, 20, Opaque}));
}

TEST(TopViewImageTest, BlockedIsRedOverHalfTheHeight)
{
    World world = FlatWorld();
    world.attributes = std::make_unique<TerrainAttributesFile>();
    world.attributes->cells[CellIndex(1, 0)] = static_cast<std::uint8_t>(BlockedWallBit);

    const RgbaImage image = WorldImage(world, ViewMode::Attributes, {});

    EXPECT_EQ(Pixel(image, 0, 0), (Rgba{50, 50, 50, Opaque}));
    EXPECT_EQ(Pixel(image, 1, 0), (Rgba{200, 40, 40, Opaque}));
}

TEST(TopViewImageTest, BlockedWinsOverSafe)
{
    World world = FlatWorld();
    world.attributes = std::make_unique<TerrainAttributesFile>();
    world.attributes->cells[CellIndex(0, 0)] =
        static_cast<std::uint8_t>(BlockedWallBit | HiddenCellBit | SafeZoneWallBit);
    world.attributes->cells[CellIndex(1, 0)] = static_cast<std::uint8_t>(HiddenCellBit | SafeZoneWallBit);
    world.attributes->cells[CellIndex(2, 0)] = static_cast<std::uint8_t>(SafeZoneWallBit);

    const RgbaImage image = WorldImage(world, ViewMode::Attributes, {});

    EXPECT_EQ(Pixel(image, 0, 0), (Rgba{200, 40, 40, Opaque}));
    EXPECT_EQ(Pixel(image, 1, 0), (Rgba{20, 20, 20, Opaque}));
    EXPECT_EQ(Pixel(image, 2, 0), (Rgba{40, 160, 70, Opaque}));
}

TEST(TopViewImageTest, ServerAttributesReadTheServersCopy)
{
    World world = FlatWorld();
    world.attributes = std::make_unique<TerrainAttributesFile>();
    world.serverAttributes = std::make_unique<ServerAttributesFile>();
    world.serverAttributes->cells[CellIndex(2, 3)] = static_cast<std::uint8_t>(SafeZoneWallBit);

    const RgbaImage image = WorldImage(world, ViewMode::ServerAttributes, {});

    EXPECT_EQ(Pixel(image, 2, 3), (Rgba{40, 160, 70, Opaque}));
    EXPECT_EQ(Pixel(image, 3, 2), (Rgba{50, 50, 50, Opaque}));
}

TEST(TopViewImageTest, AMissingLayerIsTheChecker)
{
    for (const ViewMode mode : {ViewMode::Heights, ViewMode::Tiles, ViewMode::Attributes, ViewMode::ServerAttributes})
    {
        const RgbaImage image = WorldImage({}, mode, {});

        EXPECT_EQ(Pixel(image, 0, 0), (Rgba{255, 0, 255, Opaque}));
        EXPECT_EQ(Pixel(image, 7, 7), (Rgba{255, 0, 255, Opaque}));
        EXPECT_EQ(Pixel(image, 8, 7), (Rgba{0, 0, 0, Opaque}));
        EXPECT_EQ(Pixel(image, 7, 8), (Rgba{0, 0, 0, Opaque}));
        EXPECT_EQ(Pixel(image, 8, 8), (Rgba{255, 0, 255, Opaque}));
    }
}
} // namespace
