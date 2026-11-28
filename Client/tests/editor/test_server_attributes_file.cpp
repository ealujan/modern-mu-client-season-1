#include "ServerData/ServerAttributesFile.h"

#include "Data/DataError.h"
#include "Data/Terrain/TerrainGrid.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::Data::Terrain::TerrainCellCount;
using Client::ServerData::ReadServerAttributesFile;
using Client::ServerData::ServerAttributesHeaderSize;
using Client::ServerData::ServerAttributesSize;
using Client::ServerData::WriteServerAttributesFile;
using Client::Tests::SameBytes;

using Header = std::array<std::byte, ServerAttributesHeaderSize>;

constexpr Header ServerHeader{std::byte{0x00}, std::byte{0xFF}, std::byte{0xFF}};

std::uint8_t CellPattern(std::size_t cell)
{
    return static_cast<std::uint8_t>(cell * 7 % 251);
}

std::vector<std::byte> ServerFile(const Header& header)
{
    std::vector<std::byte> file(header.begin(), header.end());
    for (std::size_t cell = 0; cell < TerrainCellCount; ++cell)
    {
        file.push_back(std::byte{CellPattern(cell)});
    }
    return file;
}

TEST(ServerAttributesFileTest, ReadsTheHeaderAndTheCells)
{
    const auto read = ReadServerAttributesFile(ServerFile(ServerHeader));

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value()->header, ServerHeader);
    for (std::size_t cell = 0; cell < TerrainCellCount; ++cell)
    {
        ASSERT_EQ(read.Value()->cells[cell], CellPattern(cell)) << cell;
    }
    EXPECT_TRUE(read.Value()->tail.empty());
}

TEST(ServerAttributesFileTest, WritesWhatItRead)
{
    const std::vector<std::byte> file = ServerFile(ServerHeader);

    const auto read = ReadServerAttributesFile(file);

    ASSERT_TRUE(read.HasValue());
    EXPECT_TRUE(SameBytes(WriteServerAttributesFile(*read.Value()), file));
}

TEST(ServerAttributesFileTest, KeepsTheHeaderAsItIs)
{
    constexpr Header Other{std::byte{0x2A}, std::byte{0x10}, std::byte{0x20}};
    const std::vector<std::byte> file = ServerFile(Other);

    const auto read = ReadServerAttributesFile(file);

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value()->header, Other);
    EXPECT_TRUE(SameBytes(WriteServerAttributesFile(*read.Value()), file));
}

TEST(ServerAttributesFileTest, KeepsTheBytesAfterTheCells)
{
    std::vector<std::byte> file = ServerFile(ServerHeader);
    const std::vector<std::byte> tail{std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};
    file.insert(file.end(), tail.begin(), tail.end());

    const auto read = ReadServerAttributesFile(file);

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value()->tail, tail);
    EXPECT_TRUE(SameBytes(WriteServerAttributesFile(*read.Value()), file));
}

TEST(ServerAttributesFileTest, AShortFileIsAnError)
{
    std::vector<std::byte> file = ServerFile(ServerHeader);
    file.pop_back();
    ASSERT_EQ(file.size(), ServerAttributesSize - 1);

    const auto read = ReadServerAttributesFile(file);

    ASSERT_FALSE(read.HasValue());
    EXPECT_EQ(read.Error(), DataError::FileTooShort);
}
} // namespace
