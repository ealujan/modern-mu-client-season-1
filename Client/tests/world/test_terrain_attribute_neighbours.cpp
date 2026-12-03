#include "Terrain/TerrainAttributeNeighbours.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Terrain/WorldTerrain.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>

// What the original has before its attribute table (0x7d0d348), which 0x5f8290 and 0x5f82c0 read with a cell outside
// the map (Q-C1837).
namespace
{
using Client::Terrain::TerrainAttributeNeighbourAt;
using Client::Terrain::TerrainAttributeNeighbourError;
using Client::Terrain::TerrainAttributeNeighbours;

constexpr std::uint16_t EveryBit = 0xffff;

struct Around
{
    std::array<std::byte, Client::Data::Terrain::TerrainHeightsBitmapHeaderSize> header{};
    std::unique_ptr<Client::Data::Terrain::TerrainLayer<float>> alpha =
        std::make_unique<Client::Data::Terrain::TerrainLayer<float>>();

    Around()
    {
        for (std::size_t at = 0; at < header.size(); ++at)
            header[at] = static_cast<std::byte>((at * 7 + 3) & 0xff);
    }

    [[nodiscard]] TerrainAttributeNeighbours Neighbours() const
    {
        return {.heightsHeader = &header, .mappingAlpha = alpha.get()};
    }

    [[nodiscard]] std::uint16_t HeaderWord(std::size_t at) const
    {
        return static_cast<std::uint16_t>(std::to_integer<unsigned>(header[at]) |
                                          (std::to_integer<unsigned>(header[at + 1]) << 8));
    }
};

// 0x5f9212 copies the header to 0x7d0ced8..0x7d0d30f: the row before the table starts at its byte 0x270.
TEST(TerrainAttributeNeighboursTest, TheHeightsHeaderLiesBeforeTheTable)
{
    const Around around;
    const auto first = TerrainAttributeNeighbourAt(around.Neighbours(), 0x07d0ced8, EveryBit);
    ASSERT_TRUE(first.HasValue());
    EXPECT_EQ(first.Value(), around.HeaderWord(0));
    const auto rowBefore = TerrainAttributeNeighbourAt(around.Neighbours(), 0x07d0d148, EveryBit);
    ASSERT_TRUE(rowBefore.HasValue());
    EXPECT_EQ(rowBefore.Value(), around.HeaderWord(0x270));
    const auto last = TerrainAttributeNeighbourAt(around.Neighbours(), 0x07d0d30e, EveryBit);
    ASSERT_TRUE(last.HasValue());
    EXPECT_EQ(last.Value(), around.HeaderWord(0x436));
}

// 0x7d0d310..0x7d0d347 is .bss nobody writes, except 0x7d0d31c: 0 after 0x5fc2d4 and 2 after 0x5fc349.
TEST(TerrainAttributeNeighboursTest, BetweenTheHeaderAndTheTableOnlyTheTerrainPassIsNotZero)
{
    const TerrainAttributeNeighbours nothing;
    for (const std::uint32_t address : {0x07d0d310u, 0x07d0d31au, 0x07d0d31eu, 0x07d0d320u, 0x07d0d346u})
    {
        SCOPED_TRACE(address);
        const auto word = TerrainAttributeNeighbourAt(nothing, address, EveryBit);
        ASSERT_TRUE(word.HasValue());
        EXPECT_EQ(word.Value(), 0);
    }
    const auto unlooked = TerrainAttributeNeighbourAt(nothing, 0x07d0d31c, 0xfffd);
    ASSERT_TRUE(unlooked.HasValue());
    EXPECT_EQ(unlooked.Value(), 0);
    const auto looked = TerrainAttributeNeighbourAt(nothing, 0x07d0d31c, 0x0002);
    ASSERT_FALSE(looked.HasValue());
    EXPECT_EQ(looked.Error(), TerrainAttributeNeighbourError::TerrainPass);
}

// 0x7d0ce9c..0x7d0ced7: the five corners 0x5fbb00 computes for each drawn frame.
TEST(TerrainAttributeNeighboursTest, TheFrustumCornersAreNotRepresented)
{
    const Around around;
    for (const std::uint32_t address : {0x07d0ce9cu, 0x07d0ceb0u, 0x07d0ced6u})
    {
        SCOPED_TRACE(address);
        const auto word = TerrainAttributeNeighbourAt(around.Neighbours(), address, EveryBit);
        ASSERT_FALSE(word.HasValue());
        EXPECT_EQ(word.Error(), TerrainAttributeNeighbourError::Frustum);
    }
}

// 0x7d0ccc4..0x7d0ce9b: 0x5fc380 writes the WORD 0x5ac at 0x7d0ccca, 8.0f at 0x7d0ccd4 and 1.0f at 0x7d0cddc, and
// nothing else writes there.
TEST(TerrainAttributeNeighboursTest, TheObjectNobodyDrawsKeepsItsThreeWrites)
{
    const TerrainAttributeNeighbours nothing;
    struct Expected
    {
        std::uint32_t address;
        std::uint16_t word;
    };
    for (const Expected& expected : {Expected{0x07d0ccc4, 0}, Expected{0x07d0ccc8, 0}, Expected{0x07d0ccca, 0x05ac},
                                     Expected{0x07d0ccd4, 0}, Expected{0x07d0ccd6, 0x4100}, Expected{0x07d0cddc, 0},
                                     Expected{0x07d0cdde, 0x3f80}, Expected{0x07d0cdaa, 0}, Expected{0x07d0ce9a, 0}})
    {
        SCOPED_TRACE(expected.address);
        const auto word = TerrainAttributeNeighbourAt(nothing, expected.address, EveryBit);
        ASSERT_TRUE(word.HasValue());
        EXPECT_EQ(word.Value(), expected.word);
    }
}

// 0x7ccccc4..0x7d0ccc3: a float per cell, the .map's byte times 0x6b88f8.
TEST(TerrainAttributeNeighboursTest, BelowTheObjectEachAlphaGivesItsTwoHalves)
{
    Around around;
    (*around.alpha)[0] = std::bit_cast<float>(0x3e4cccceu);
    (*around.alpha)[Client::Data::Terrain::TerrainCellCount - 1] = 1.0f;
    struct Expected
    {
        std::uint32_t address;
        std::uint16_t word;
    };
    for (const Expected& expected : {Expected{0x07ccccc4, 0xccce}, Expected{0x07ccccc6, 0x3e4c},
                                     Expected{0x07ccccc8, 0}, Expected{0x07d0ccc0, 0}, Expected{0x07d0ccc2, 0x3f80}})
    {
        SCOPED_TRACE(expected.address);
        const auto word = TerrainAttributeNeighbourAt(around.Neighbours(), expected.address, EveryBit);
        ASSERT_TRUE(word.HasValue());
        EXPECT_EQ(word.Value(), expected.word);
    }
}

TEST(TerrainAttributeNeighboursTest, AfterTheTableOrBelowTheAlphaItSaysSo)
{
    const Around around;
    for (const std::uint32_t address : {0x07d2d348u, 0x07d2d35cu, 0x07ccccc2u, 0u, 0xfffffffeu})
    {
        SCOPED_TRACE(address);
        const auto word = TerrainAttributeNeighbourAt(around.Neighbours(), address, EveryBit);
        ASSERT_FALSE(word.HasValue());
        EXPECT_EQ(word.Error(), TerrainAttributeNeighbourError::Unrepresented);
    }
}

TEST(TerrainAttributeNeighboursTest, WithoutTheFileAnAddressOfItsBytesStops)
{
    const TerrainAttributeNeighbours nothing;
    for (const std::uint32_t address : {0x07d0d148u, 0x07d0ccc2u})
    {
        SCOPED_TRACE(address);
        const auto word = TerrainAttributeNeighbourAt(nothing, address, EveryBit);
        ASSERT_FALSE(word.HasValue());
        EXPECT_EQ(word.Error(), TerrainAttributeNeighbourError::MissingData);
    }
}

TEST(TerrainAttributeNeighboursTest, ATerrainGivesItsHeightsHeaderAndItsAlpha)
{
    Client::Terrain::WorldTerrain terrain;
    const TerrainAttributeNeighbours empty = Client::Terrain::TerrainAttributeNeighboursOf(terrain);
    EXPECT_EQ(empty.heightsHeader, nullptr);
    EXPECT_EQ(empty.mappingAlpha, nullptr);
    terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    terrain.mapping = std::make_unique<Client::Data::Terrain::TerrainMapping>();
    const TerrainAttributeNeighbours loaded = Client::Terrain::TerrainAttributeNeighboursOf(terrain);
    EXPECT_EQ(loaded.heightsHeader, &terrain.heights->bitmapHeader);
    EXPECT_EQ(loaded.mappingAlpha, &terrain.mapping->alpha);
}
} // namespace
