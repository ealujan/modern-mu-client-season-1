#include "Terrain/TerrainAttributeQuery.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Terrain/ITerrainAttributeQuerySource.h"
#include "Terrain/TerrainAttributeNeighbours.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <cstdint>
#include <memory>
#include <vector>

namespace
{
class Source final : public Client::Terrain::ITerrainAttributeQuerySource
{
public:
    std::unique_ptr<Client::Data::Terrain::TerrainAttributes> table =
        std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    std::vector<int> events;
    std::array<float, 2> scales{-0.01f, -0.01f};
    std::size_t scaleIndex = 0;
    float ReadScale() override
    {
        events.push_back(1);
        return scales.at(scaleIndex++);
    }
    const Client::Data::Terrain::TerrainAttributes& Attributes() override
    {
        events.push_back(2);
        return *table;
    }
};
} // namespace

TEST(TerrainAttributeQueryTest, ReturnsFullWordInAddressHighHalf)
{
    Source source;
    // Y=350 -> -3, X=250 -> -2: word 770, native address 0x07d0d94c.
    source.table->cells[770] = 0xab08;
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 250.0f, 350.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d0ab08U);
    EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
}

TEST(TerrainAttributeQueryTest, PreservesWordClassesAndReadsLiveTableEveryCall)
{
    Source source;
    const std::array<std::uint16_t, 5> words{0, 1, 8, 0x8000, 0xffff};
    for (const auto word : words)
    {
        source.scaleIndex = 0;
        source.table->cells[0] = word;
        const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 0.0f, 0.0f);
        ASSERT_TRUE(result.HasValue());
        EXPECT_EQ(result.Value(), 0x07d00000U | word);
    }
}

TEST(TerrainAttributeQueryTest, TruncatesExactBinary32ProductWithoutFloatStore)
{
    Source source;
    source.table->cells[0] = 0x1111;
    source.table->cells[1] = 0x2222;
    // 100 * K is greater than -1; an intermediate float store would round it to -1.
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 100.0f, 0.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d01111U);
}

TEST(TerrainAttributeQueryTest, RereadsScaleForXAfterY)
{
    Source source;
    source.scales = {-1.0f, -2.0f};
    source.table->cells[778] = 0x3456;
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 5.0f, 3.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d03456U);
    EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
}

TEST(TerrainAttributeQueryTest, CombinesSignedCoordinatesBeforeCheckingAddress)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[0] = 0x78ab;
    // X=256 makes up for a negative row; there is no per-axis modulo and no signed guard.
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 256.0f, -1.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d078abU);
}

TEST(TerrainAttributeQueryTest, UsesLow32OfSigned64AndWrapsByteOffset)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[0] = 0x4567;
    // +/-2^32 lose the high dword; -2^31 doubles to zero with uint32 wrap.
    const std::array<float, 4> coordinates{0x1p32f, -0x1p32f, -0x1p31f, -0x1p63f};
    for (const float x : coordinates)
    {
        source.scaleIndex = 0;
        const auto result = Client::Terrain::TerrainAttributeQueryAt(source, x, 0.0f);
        ASSERT_TRUE(result.HasValue());
        EXPECT_EQ(result.Value(), 0x07d04567U);
    }
}

TEST(TerrainAttributeQueryTest, ContinuesAfterMaskedInvalidConversion)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[256] = 0x80ff;
    const std::array<float, 4> coordinates{std::numeric_limits<float>::quiet_NaN(),
                                           std::numeric_limits<float>::infinity(),
                                           -std::numeric_limits<float>::infinity(), 0x1p63f};
    for (const float x : coordinates)
    {
        source.scaleIndex = 0;
        const auto result = Client::Terrain::TerrainAttributeQueryAt(source, x, -1.0f);
        ASSERT_TRUE(result.HasValue());
        EXPECT_EQ(result.Value(), 0x07d080ffU);
        EXPECT_EQ(source.scaleIndex, 2U);
    }
}

TEST(TerrainAttributeQueryTest, AcceptsLastWordAndPreservesCalculatedAddressHighHalf)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[65535] = 0xcdef;
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, -65535.0f, 0.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d2cdefU);
}

TEST(TerrainAttributeQueryTest, ReportsOnlyUnrepresentedFinalAddressesAfterBothConversions)
{
    const std::array<float, 2> coordinates{1.0f, -65536.0f};
    for (const float x : coordinates)
    {
        Source source;
        source.scales = {1.0f, 1.0f};
        const auto result = Client::Terrain::TerrainAttributeQueryAt(source, x, 0.0f);
        ASSERT_FALSE(result.HasValue());
        EXPECT_EQ(result.Error(), Client::Terrain::TerrainAttributeQueryError::UnrepresentedAddress);
        EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
    }
}

TEST(TerrainAttributeQueryTest, TruncatesYProductWithoutFloatStore)
{
    Source source;
    source.table->cells[0] = 0x1357;
    source.table->cells[256] = 0x2468;
    // K=0xbc23d70a: 100*K=-0.999999977648258209228515625, truncates to zero.
    // A binary32 store before FTOL would give -1 and select cell 256.
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 0.0f, 100.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d01357U);
    EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
}

TEST(TerrainAttributeQueryTest, KeepsNonzeroLow32FromLargeX)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[0] = 0x1111;
    source.table->cells[512] = 0x5a08;
    // -(2^32+512) is exact in binary32: low32=0xfffffe00, offset=1024 bytes.
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, -4294967808.0f, 0.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d05a08U);
    EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
}

TEST(TerrainAttributeQueryTest, WrapsLargeRowShiftToNonzeroOffset)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[0] = 0x2222;
    source.table->cells[512] = 0x6b19;
    // Y=-(2^24+2): low32=0xfefffffe; shift8 with wrap=0xfffffe00.
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 0.0f, -16777218.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d06b19U);
    EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
}

TEST(TerrainAttributeQueryTest, KeepsNonzeroLow32FromLargeYBeforeCombiningX)
{
    Source source;
    source.scales = {1.0f, 1.0f};
    source.table->cells[0] = 0x3333;
    source.table->cells[512] = 0x7c2a;
    // Y=-(2^32+512): low32=0xfffffe00, shift8=0xfffe0000 (-131072).
    // X=130560 makes up for it down to index -512; do not drop Y for being outside signed32.
    const auto result = Client::Terrain::TerrainAttributeQueryAt(source, 130560.0f, -4294967808.0f);
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), 0x07d07c2aU);
    EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
}

TEST(TerrainAttributeQueryTest, ContinuesAfterMaskedInvalidYConversion)
{
    const std::array<float, 5> coordinates{std::numeric_limits<float>::quiet_NaN(),
                                           std::numeric_limits<float>::infinity(),
                                           -std::numeric_limits<float>::infinity(), 0x1p63f, -0x1p63f};
    for (const float y : coordinates)
    {
        Source source;
        source.scales = {1.0f, 1.0f};
        source.table->cells[0] = 0x4444;
        source.table->cells[1] = 0x8d3b;
        // A masked invalid gives lowY=0; a valid -2^63 also has a zero low32.
        // X=-1 selects cell 1: the second read and conversion must complete.
        const auto result = Client::Terrain::TerrainAttributeQueryAt(source, -1.0f, y);
        ASSERT_TRUE(result.HasValue());
        EXPECT_EQ(result.Value(), 0x07d08d3bU);
        EXPECT_EQ(source.events, (std::vector<int>{1, 1, 2}));
    }
}

TEST(TerrainAttributeQueryTest, TheCanonicalWorldOverloadKeepsNegativeScaleAndNoIntermediateFloatStore)
{
    auto attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    attributes->cells[513] = 0x0100;
    attributes->cells[256] = 0x8008;
    const auto middle = Client::Terrain::TerrainAttributeQueryAt(*attributes, 150.0f, 250.0f);
    ASSERT_TRUE(middle.HasValue());
    EXPECT_EQ(middle.Value() & 0xffff, 0x100u);
    const auto boundary = Client::Terrain::TerrainAttributeQueryAt(*attributes, 100.0f, 200.0f);
    ASSERT_TRUE(boundary.HasValue());
    EXPECT_EQ(boundary.Value() & 0xffff, 0x8008u);
}

// 0x5f82df with a negative coordinate: 0x7d0d348 − index · 2 falls before the table, where the heights file's header
// lies (Q-C1837). The high half is the address's, as inside the table.
TEST(TerrainAttributeQueryTest, WithTheNeighboursAnAddressBeforeTheTableGivesItsWord)
{
    const auto attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    std::array<std::byte, Client::Data::Terrain::TerrainHeightsBitmapHeaderSize> header{};
    header[0x270] = std::byte{0x08};
    header[0x271] = std::byte{0x01};
    const Client::Terrain::TerrainAttributeNeighbours neighbours{.heightsHeader = &header};
    constexpr std::uint16_t Wall = 0x100;

    attributes->cells[513] = 0x0100;
    const auto inside = Client::Terrain::TerrainAttributeQueryAt(*attributes, neighbours, 150.0f, 250.0f, Wall);
    ASSERT_TRUE(inside.HasValue());
    EXPECT_EQ(inside.Value(), 0x07d00100u);
    // −200 · −0.01f is 1.99…: row 1 and column 0, and 0x7d0d348 − 0x200 is the header's byte 0x270.
    const auto before = Client::Terrain::TerrainAttributeQueryAt(*attributes, neighbours, 0.0f, -200.0f, Wall);
    ASSERT_TRUE(before.HasValue());
    EXPECT_EQ(before.Value(), 0x07d00108u);
    // Column 22 of row 0 is 0x7d0d31c, which stops with its bit 0x02 among the tested ones; column 60 of row 2 is in
    // the frustum (0x7d0ce9c).
    const auto pass = Client::Terrain::TerrainAttributeQueryAt(*attributes, neighbours, -2250.0f, 0.0f, 0x02);
    ASSERT_FALSE(pass.HasValue());
    EXPECT_EQ(pass.Error(), Client::Terrain::TerrainAttributeQueryError::UnrepresentedAddress);
    const auto unlooked = Client::Terrain::TerrainAttributeQueryAt(*attributes, neighbours, -2250.0f, 0.0f, Wall);
    ASSERT_TRUE(unlooked.HasValue());
    EXPECT_EQ(unlooked.Value(), 0x07d00000u);
    const auto frustum = Client::Terrain::TerrainAttributeQueryAt(*attributes, neighbours, -6050.0f, -250.0f, Wall);
    ASSERT_FALSE(frustum.HasValue());
    EXPECT_EQ(frustum.Error(), Client::Terrain::TerrainAttributeQueryError::UnrepresentedAddress);
    const auto after = Client::Terrain::TerrainAttributeQueryAt(*attributes, neighbours, 0.0f, 25700.0f, Wall);
    ASSERT_FALSE(after.HasValue());
    const Client::Terrain::TerrainAttributeNeighbours nothing;
    const auto unread = Client::Terrain::TerrainAttributeQueryAt(*attributes, nothing, 0.0f, -200.0f, Wall);
    ASSERT_FALSE(unread.HasValue());
    EXPECT_EQ(unread.Error(), Client::Terrain::TerrainAttributeQueryError::UnrepresentedAddress);
}
