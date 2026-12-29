#include "Tables/TextTable.h"

#include "Core/MixedText.h"
#include "Core/Windows1252.h"
#include "Ui/GameText.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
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
        const std::optional<std::string_view> text = loaded.Value().Record(index);
        ASSERT_TRUE(text.has_value()) << "el texto " << index;
        if (text->size() == TextRecordSize)
        {
            ++fullRecords;
        }
    }
    // Q-C07: record 7 fills its 300 bytes without '\0', and it is the only one.
    const std::optional<std::string_view> seventh = loaded.Value().Record(7);
    ASSERT_TRUE(seventh.has_value());
    EXPECT_EQ(seventh->size(), TextRecordSize);
    EXPECT_EQ(fullRecords, 1u);
}

TEST_F(GoldenTextTable, TheTextsAreUtf8AndTheRecordsTheFilesBytes)
{
    const auto path = DataFile(TextFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto loaded = LoadTextTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(loaded.Value().Text(457), "Operaci\xc3\xb3n ");
    EXPECT_EQ(loaded.Value().Record(457), "Operaci\xf3n ");
    EXPECT_EQ(loaded.Value().Text(270), "\xc2\xa1Hola ");
    EXPECT_EQ(loaded.Value().Record(270), "\xa1Hola ");
}

// The texts in Korean of HackShield, which no code reads by their number: the only ones with a pair of bytes that is a
// letter of UTF-8.
constexpr std::size_t FirstKoreanText = 1450;
constexpr std::size_t LastKoreanText = 1456;

// The tolerant reader changes no text of the file, and a count of letters gives the same rows before and after the
// decoding.
TEST_F(GoldenTextTable, EveryTextReadsAndCountsTheSameInBothEncodings)
{
    const auto path = DataFile(TextFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    const auto loaded = LoadTextTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(loaded.HasValue());

    std::size_t accented = 0;
    for (std::size_t index = 0; index < TextCount; ++index)
    {
        const std::optional<std::string_view> text = loaded.Value().Record(index);
        ASSERT_TRUE(text.has_value()) << "el texto " << index;
        const bool korean = index >= FirstKoreanText && index <= LastKoreanText;
        if (korean || std::ranges::none_of(*text, [](char byte) { return static_cast<unsigned char>(byte) >= 0x80; }))
            continue;
        ++accented;
        const std::string utf8 = Client::Core::DecodeWindows1252(*text);
        // On failure it gives the index: game texts are never printed.
        EXPECT_TRUE(Client::Core::ReadMixed(*text) == utf8) << "el texto " << index;
        std::vector<std::string> rows = Client::Ui::SplitIntoLines(*text, 4, 0x1a);
        for (std::string& row : rows)
            row = Client::Core::DecodeWindows1252(row);
        EXPECT_TRUE(Client::Ui::SplitIntoLines(utf8, 4, 0x1a) == rows) << "el texto " << index;
    }
    EXPECT_EQ(accented, 251u);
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
