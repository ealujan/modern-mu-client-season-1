#include "Tables/GateTableFile.h"

#include "Data/DataError.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"
#include "support/GateFiles.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::Tables::GateCount;
using Client::Tables::GateRecord;
using Client::Tables::GateTableFile;
using Client::Tables::GateTableSize;
using Client::Tables::LoadGateTable;
using Client::Tables::ReadGateRecord;
using Client::Tables::ReadGateTableFile;
using Client::Tables::WriteGateTableFile;
using Client::Tests::GateTableBytes;
using Client::Tests::SameBytes;

constexpr GateRecord Lorencia{1, 0, 121, 232, 123, 233, 2, 0, 20};
constexpr GateRecord Siege{2, 30, 158, 34, 157, 36, 0, 0, 0};
constexpr std::size_t LastGate = GateCount - 1;

TEST(GateTableFileTest, ReadsEveryRecord)
{
    const auto read = ReadGateTableFile(GateTableBytes({{1, Lorencia}, {LastGate, Siege}}));

    ASSERT_TRUE(read.HasValue());
    for (std::size_t gate = 0; gate < GateCount; ++gate)
    {
        const GateRecord expected = gate == 1 ? Lorencia : (gate == LastGate ? Siege : GateRecord{});
        EXPECT_EQ(read.Value().gates[gate], expected) << gate;
    }
    EXPECT_TRUE(read.Value().tail.empty());
}

TEST(GateTableFileTest, WritesEachRecordUnderItsXor3)
{
    GateTableFile gates;
    gates.gates[1] = Lorencia;
    gates.gates[LastGate] = Siege;

    EXPECT_TRUE(SameBytes(WriteGateTableFile(gates), GateTableBytes({{1, Lorencia}, {LastGate, Siege}})));
}

TEST(GateTableFileTest, KeepsTheBytesAfterTheTable)
{
    std::vector<std::byte> file = GateTableBytes({{1, Lorencia}});
    const std::vector<std::byte> tail{std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};
    file.insert(file.end(), tail.begin(), tail.end());

    const auto read = ReadGateTableFile(file);

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().tail, tail);
    EXPECT_TRUE(SameBytes(WriteGateTableFile(read.Value()), file));
}

TEST(GateTableFileTest, AShortFileIsAnError)
{
    const auto read = ReadGateTableFile(std::vector<std::byte>(GateTableSize - 1));

    ASSERT_FALSE(read.HasValue());
    EXPECT_EQ(read.Error(), DataError::FileTooShort);
}

TEST(GateTableFileTest, LoadGateTableReadsAnEdit)
{
    constexpr std::size_t Gate = 7;
    auto read = ReadGateTableFile(GateTableBytes({{Gate, Lorencia}}));
    ASSERT_TRUE(read.HasValue());
    GateTableFile gates = read.Value();
    gates.gates[Gate].level = 50;

    const auto loaded = LoadGateTable(WriteGateTableFile(gates));

    ASSERT_TRUE(loaded.HasValue());
    const std::optional<GateRecord> record = ReadGateRecord(loaded.Value(), Gate);
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->level, 50);
    EXPECT_EQ(record->map, Lorencia.map);
}
} // namespace
