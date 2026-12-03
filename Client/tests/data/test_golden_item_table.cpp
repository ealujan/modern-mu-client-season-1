#include "Tables/ItemTable.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/TableFiles.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The real Item.bmd: the golden folder's and, if present, the original's memory dump
// (Client/tests/support/GoldenDir.h).
namespace
{
using Client::Tables::ItemCount;
using Client::Tables::ItemTableSize;
using Client::Tables::LoadItemTable;
using Client::Tests::DeviasCapture;
using Client::Tests::FirstRecordThatDiffers;
using Client::Tests::ReadFileBytes;

using GoldenItemTable = Client::Tests::GoldenDataTest;
using MemoryItemTable = Client::Tests::MemoryDumpTest;

constexpr std::string_view ItemFile = "Local\\Item.bmd";
constexpr std::size_t LabExtraBytes = 0x50; // what the lab's Item.bmd carries after the checksum

// Q-C01: the lab's Item.bmd carries 0x50 bytes after the checksum and fails its own, and the original loads it all the
// same. So does MuRet, and reports it.
TEST_F(GoldenItemTable, LoadsTheRealFileAlthoughItsChecksumDoesNotMatch)
{
    const auto path = DataFile(ItemFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->size(), ItemTableSize + sizeof(std::uint32_t) + LabExtraBytes); // 688.212 bytes

    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_FALSE(loaded.Value().checksumMatches);
    EXPECT_EQ(loaded.Value().table.Count(), ItemCount);
}

// The same folder's itemtest.bmd has the exact size and does pass its checksum.
TEST_F(GoldenItemTable, ItemTestBmdPassesItsChecksum)
{
    const auto path = DataFile("Local\\itemtest.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_TRUE(loaded.Value().checksumMatches);
}

// Each record is the one the original main.exe held in memory (0x07758550's table) after loading the same Item.bmd: the
// one whose checksum does not match.
TEST_F(MemoryItemTable, EqualsTheOriginalsMemory)
{
    const auto path = DataFile(ItemFile);
    const auto dump = DumpFile(DeviasCapture, "s31_item.bin");
    ASSERT_TRUE(path.has_value());
    ASSERT_TRUE(dump.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    const std::optional<std::vector<char>> memory = ReadFileBytes(*dump);
    ASSERT_TRUE(file.has_value());
    ASSERT_TRUE(memory.has_value());
    ASSERT_EQ(memory->size(), ItemTableSize);

    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(FirstRecordThatDiffers(loaded.Value().table, std::as_bytes(std::span(*memory))), std::nullopt);
}
} // namespace
