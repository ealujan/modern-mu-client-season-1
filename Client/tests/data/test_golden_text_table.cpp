#include "Tables/TextTable.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The real Text.bmd: the golden folder's and, if present, the original's memory dump
// (Client/tests/support/GoldenDir.h).
namespace
{
using Client::Tables::LoadTextTable;
using Client::Tables::TextCount;
using Client::Tables::TextRecordSize;
using Client::Tables::TextTableSize;
using Client::Tests::DeviasCapture;
using Client::Tests::ReadFileBytes;

using GoldenTextTable = Client::Tests::GoldenDataTest;
using MemoryTextTable = Client::Tests::MemoryDumpTest;

constexpr std::string_view TextFile = "Local\\Text.bmd";

TEST_F(GoldenTextTable, LoadsTheRealFile)
{
    const auto path = DataFile(TextFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->size(), TextTableSize); // 614.400 bytes

    const auto loaded = LoadTextTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    std::size_t fullRecords = 0;
    for (std::size_t index = 0; index < TextCount; ++index)
    {
        const std::optional<std::string_view> text = loaded.Value().Text(index);
        ASSERT_TRUE(text.has_value()) << "el texto " << index;
        if (text->size() == TextRecordSize)
        {
            ++fullRecords;
        }
    }
    // Q-C07: record 7 fills its 300 bytes without '\0', and it is the only one.
    const std::optional<std::string_view> seventh = loaded.Value().Text(7);
    ASSERT_TRUE(seventh.has_value());
    EXPECT_EQ(seventh->size(), TextRecordSize);
    EXPECT_EQ(fullRecords, 1u);
}

// The strongest oracle: each text MuRet gives comes from the record the original main.exe held in memory (g_GlobalText,
// 0x076BD1DC) after loading the same file; comparing against the file would only prove the XOR3 undoes. The record is
// cut as MuRet cuts it, at the first '\0' or at 300 bytes (Q-C07): the original reads text 7 as a C string running into
// record 8, which is not copied.
TEST_F(MemoryTextTable, EqualsTheOriginalsMemory)
{
    const auto path = DataFile(TextFile);
    const auto dump = DumpFile(DeviasCapture, "s31_text.bin");
    ASSERT_TRUE(path.has_value());
    ASSERT_TRUE(dump.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    const std::optional<std::vector<char>> memory = ReadFileBytes(*dump);
    ASSERT_TRUE(file.has_value());
    ASSERT_TRUE(memory.has_value());
    ASSERT_EQ(memory->size(), TextTableSize);

    const auto loaded = LoadTextTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    for (std::size_t index = 0; index < TextCount; ++index)
    {
        const std::string_view record(memory->data() + index * TextRecordSize, TextRecordSize);
        const std::string_view original = record.substr(0, record.find('\0'));
        const std::optional<std::string_view> text = loaded.Value().Text(index);
        ASSERT_TRUE(text.has_value()) << "el texto " << index;
        // On failure it gives the index and the lengths, not the texts: game texts are never printed.
        ASSERT_TRUE(*text == original) << "el texto " << index << ": " << text->size() << " bytes contra "
                                       << original.size();
    }
}
} // namespace
