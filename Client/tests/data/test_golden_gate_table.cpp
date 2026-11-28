#include "Tables/GateTable.h"
#include "Tables/GateTableFile.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/SameBytes.h"
#include "support/TableFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// Gate.bmd real: el de la carpeta golden y, si está, el volcado de la memoria del original
// (Client/tests/support/GoldenDir.h).
namespace
{
using Client::Tables::GateCount;
using Client::Tables::GateTableSize;
using Client::Tables::LoadGateTable;
using Client::Tables::ReadGateTableFile;
using Client::Tables::WriteGateTableFile;
using Client::Tests::DeviasCapture;
using Client::Tests::FirstRecordThatDiffers;
using Client::Tests::ReadFileBytes;
using Client::Tests::SameBytes;

using GoldenGateTable = Client::Tests::GoldenDataTest;
using MemoryGateTable = Client::Tests::MemoryDumpTest;

// El original lo abre de Data\, no de Data\Local\ (0x6d2aec, "Data\\Gate.bmd").
constexpr std::string_view GateFile = "Gate.bmd";

TEST_F(GoldenGateTable, LoadsTheRealFile)
{
    const auto path = DataFile(GateFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->size(), GateTableSize);

    const auto loaded = LoadGateTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(loaded.Value().Count(), GateCount);
}

TEST_F(GoldenGateTable, EveryGateTableIsWrittenBackTheSame)
{
    for (const std::string_view name : std::array<std::string_view, 2>{GateFile, "Gatetest.bmd"})
    {
        const auto path = DataFile(name);
        ASSERT_TRUE(path.has_value()) << name;
        const std::optional<std::vector<char>> file = ReadFileBytes(*path);
        ASSERT_TRUE(file.has_value()) << name;
        const std::span<const std::byte> bytes = std::as_bytes(std::span(*file));

        const auto read = ReadGateTableFile(bytes);

        ASSERT_TRUE(read.HasValue()) << name;
        EXPECT_TRUE(SameBytes(WriteGateTableFile(read.Value()), bytes)) << name;
    }
}

// Cada registro es el que tenía en memoria el main.exe original (la tabla de 0x07688AB8) después
// de cargar el mismo archivo.
TEST_F(MemoryGateTable, EqualsTheOriginalsMemory)
{
    const auto path = DataFile(GateFile);
    const auto dump = DumpFile(DeviasCapture, "s31_gate.bin");
    ASSERT_TRUE(path.has_value());
    ASSERT_TRUE(dump.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    const std::optional<std::vector<char>> memory = ReadFileBytes(*dump);
    ASSERT_TRUE(file.has_value());
    ASSERT_TRUE(memory.has_value());
    ASSERT_EQ(memory->size(), GateTableSize);

    const auto loaded = LoadGateTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(FirstRecordThatDiffers(loaded.Value(), std::as_bytes(std::span(*memory))), std::nullopt);
}
} // namespace
