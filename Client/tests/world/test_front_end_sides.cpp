#include "Terrain/FrontEndSides.h"

#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainLight.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Maps/MapId.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>

// MuRet's own retouch of the front end's sides (ADR 0031 decision 9): the added objects and the login's shore.
namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Terrain::HiddenCellBit;

// The cells left of this column stay visible, the rest hidden, as world 56's are around the shore.
constexpr std::uint8_t FirstHiddenColumn = 112;
constexpr float Red = 1.0f / 255.0f;

// A terrain with every cell hidden from FirstHiddenColumn on, flat at 0, and visible cells whose red light is their
// column times Red.
Client::Terrain::WorldTerrain LoginTerrain()
{
    Client::Terrain::WorldTerrain terrain;
    terrain.mapping = std::make_unique<Client::Data::Terrain::TerrainMapping>();
    terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    terrain.rawLight = std::make_unique<Client::Data::Terrain::TerrainLight>();
    for (int y = 0; y < 256; ++y)
    {
        for (int x = 0; x < 256; ++x)
        {
            const std::size_t cell = CellIndex(static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y));
            terrain.attributes->cells[cell] = x < FirstHiddenColumn ? 0 : HiddenCellBit;
            terrain.mapping->layer1[cell] = 1;
            terrain.rawLight->cells[cell] = {static_cast<float>(x) * Red, 0.5f, 0.5f};
        }
    }
    terrain.lighting = Client::Terrain::ShadeTerrainLight(*terrain.rawLight, *terrain.heights,
                                                          Client::Maps::LowByte(Client::Maps::LoginMap));
    return terrain;
}

TEST(FrontEndSides, OnlyTheFrontEndsWorldsAddObjects)
{
    EXPECT_EQ(Client::Terrain::AddedObjectsOf(Client::Maps::LoginMap).size(), 34u);
    EXPECT_EQ(Client::Terrain::AddedObjectsOf(Client::Maps::CharacterSelectMap).size(), 36u);
    EXPECT_TRUE(Client::Terrain::AddedObjectsOf(Client::Maps::MapId{0}).empty());
    EXPECT_TRUE(Client::Terrain::AddedObjectsOf(Client::Maps::MapId{2}).empty());
}

TEST(FrontEndSides, TheAddedObjectsLieInsideTheWorld)
{
    for (const Client::Maps::MapId map : {Client::Maps::LoginMap, Client::Maps::CharacterSelectMap})
    {
        for (const Client::Data::Terrain::TerrainObject& object : Client::Terrain::AddedObjectsOf(map))
        {
            EXPECT_GT(object.position[0], 0.0f);
            EXPECT_LT(object.position[0], 25600.0f);
            EXPECT_GT(object.position[1], 0.0f);
            EXPECT_LT(object.position[1], 25600.0f);
            EXPECT_GT(object.scale, 0.0f);
        }
    }
}

// Row 150 opens from 122 to 126 as water and row 200 from 112 to 124 as shore, with tile 255 above.
TEST(FrontEndSides, TheLoginOpensItsShoreAsWaterAndGround)
{
    Client::Terrain::WorldTerrain terrain = LoginTerrain();

    Client::Terrain::OpenTheLoginShore(terrain, Client::Maps::LoginMap);

    const std::size_t water = CellIndex(122, 150);
    EXPECT_EQ(terrain.attributes->cells[water] & HiddenCellBit, 0);
    EXPECT_EQ(terrain.mapping->layer1[water], 5);
    EXPECT_EQ(terrain.mapping->layer2[water], 255);
    const std::size_t shore = CellIndex(112, 200);
    EXPECT_EQ(terrain.attributes->cells[shore] & HiddenCellBit, 0);
    EXPECT_EQ(terrain.mapping->layer1[shore], 3);
    EXPECT_NE(terrain.attributes->cells[CellIndex(121, 150)] & HiddenCellBit, 0);
    EXPECT_NE(terrain.attributes->cells[CellIndex(127, 150)] & HiddenCellBit, 0);
    EXPECT_NE(terrain.attributes->cells[CellIndex(122, 149)] & HiddenCellBit, 0);
}

// The water's corners lie at byte 7 and the shore rises to byte 89 on corner row 201, times world 56's scale of 3.
TEST(FrontEndSides, TheShoreRisesFromTheWaterToTheGrass)
{
    Client::Terrain::WorldTerrain terrain = LoginTerrain();

    Client::Terrain::OpenTheLoginShore(terrain, Client::Maps::LoginMap);

    EXPECT_EQ(terrain.heights->cells[CellIndex(122, 150)], 21.0f);
    EXPECT_EQ(terrain.heights->cells[CellIndex(127, 151)], 21.0f);
    EXPECT_EQ(terrain.heights->cells[CellIndex(115, 189)], 36.0f);
    EXPECT_EQ(terrain.heights->cells[CellIndex(112, 201)], 267.0f);
    EXPECT_EQ(terrain.heights->cells[CellIndex(111, 199)], 0.0f);
}

// A cell takes the mean of the four visible cells nearest to its left; without one within 39, it keeps its own. Then
// the light is shaded again with the new heights.
TEST(FrontEndSides, EachOpenedCellTakesTheLightOfItsLeft)
{
    Client::Terrain::WorldTerrain terrain = LoginTerrain();
    for (int x = FirstHiddenColumn - 39; x < FirstHiddenColumn; ++x)
        terrain.attributes->cells[CellIndex(static_cast<std::uint8_t>(x), 150)] = HiddenCellBit;

    Client::Terrain::OpenTheLoginShore(terrain, Client::Maps::LoginMap);

    // 108, 109, 110 and 111.
    EXPECT_FLOAT_EQ(terrain.rawLight->cells[CellIndex(112, 200)][0], 109.5f * Red);
    EXPECT_FLOAT_EQ(terrain.rawLight->cells[CellIndex(124, 200)][0], 109.5f * Red);
    EXPECT_FLOAT_EQ(terrain.rawLight->cells[CellIndex(122, 150)][0], 122.0f * Red);
    const auto shaded = Client::Terrain::ShadeTerrainLight(*terrain.rawLight, *terrain.heights,
                                                           Client::Maps::LowByte(Client::Maps::LoginMap));
    EXPECT_EQ(terrain.lighting->cells[CellIndex(112, 200)], shaded->cells[CellIndex(112, 200)]);
    EXPECT_EQ(terrain.lighting->cells[CellIndex(110, 198)], shaded->cells[CellIndex(110, 198)]);
}

TEST(FrontEndSides, OtherMapsKeepTheirTerrain)
{
    Client::Terrain::WorldTerrain terrain = LoginTerrain();

    Client::Terrain::OpenTheLoginShore(terrain, Client::Maps::CharacterSelectMap);

    EXPECT_NE(terrain.attributes->cells[CellIndex(122, 150)] & HiddenCellBit, 0);
    EXPECT_EQ(terrain.heights->cells[CellIndex(122, 150)], 0.0f);
}
} // namespace
