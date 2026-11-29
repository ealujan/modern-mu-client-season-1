#include "ServerData/GateFile.h"

#include "Data/DataError.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::ServerData::GateFile;
using Client::ServerData::ServerGate;

constexpr std::string_view Header = "// Gates\r\n// Number Flag Map X1 Y1 X2 Y2 Target Dir Level\r\n";
constexpr std::string_view Lorencia = "1  \t1 \t0 \t121 \t232 \t123 \t233 \t2   \t0   \t20 \t//Lorencia para Dungeon";
constexpr std::string_view Dungeon = "2  \t2 \t1 \t107 \t247 \t110 \t247 \t0   \t1   \t0 \t//Dungeon\r\n";

std::string GatesFile()
{
    return std::string(Header) + std::string(Lorencia) + "\r\n" + "\r\n" + "\t\r\n" + std::string(Dungeon);
}

std::span<const std::byte> Bytes(std::string_view file)
{
    return std::as_bytes(std::span(file.data(), file.size()));
}

std::string Text(const std::vector<std::byte>& bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

GateFile ReadFile(std::string_view file)
{
    auto read = GateFile::Read(Bytes(file));
    if (!read.HasValue())
    {
        ADD_FAILURE() << "refused: " << file;
        return GateFile::Read({}).Value();
    }
    return std::move(read).Value();
}

bool Refuses(std::string_view file)
{
    const auto read = GateFile::Read(Bytes(file));
    return !read.HasValue() && read.Error() == DataError::InvalidData;
}

constexpr ServerGate LorenciaGate{1, 1, 0, 121, 232, 123, 233, 2, 0, 20};
constexpr ServerGate DungeonGate{2, 2, 1, 107, 247, 110, 247, 0, 1, 0};

TEST(GateFileTest, ReadsEveryGate)
{
    EXPECT_EQ(ReadFile(GatesFile()).Gates(), (std::vector<ServerGate>{LorenciaGate, DungeonGate}));
}

TEST(GateFileTest, KeepsTheTabsAndTheComments)
{
    const std::string original = GatesFile();

    EXPECT_EQ(Text(ReadFile(original).Write()), original);
}

TEST(GateFileTest, ChangesOnlyTheEditedGate)
{
    GateFile file = ReadFile(GatesFile());
    ServerGate gate = LorenciaGate;
    gate.level = 100;

    file.SetGate(0, gate);

    std::string expected = GatesFile();
    expected.replace(expected.find("\t20 \t//Lorencia"), 3, "\t100");
    EXPECT_EQ(Text(file.Write()), expected);
}

TEST(GateFileTest, AddsAGateAfterALastLineWithNoLineEnding)
{
    const std::string original = std::string(Header) + std::string(Lorencia);
    GateFile file = ReadFile(original);

    file.InsertGate(1, {3, 0, 2, 10, 20, 11, 21, 4, 1, 5});

    EXPECT_EQ(Text(file.Write()), original + "\r\n3  \t0 \t2 \t10 \t20 \t11 \t21 \t4   \t1   \t5\r\n");
}

TEST(GateFileTest, AddsAFirstGateBeforeTheFirstOne)
{
    GateFile file = ReadFile(GatesFile());

    file.InsertGate(0, {3, 0, 2, 10, 20, 11, 21, 4, 1, 5});

    EXPECT_EQ(Text(file.Write()), std::string(Header) + "3  \t0 \t2 \t10 \t20 \t11 \t21 \t4   \t1   \t5\r\n" +
                                      GatesFile().substr(Header.size()));
}

TEST(GateFileTest, RemovesAGateWithItsLine)
{
    GateFile file = ReadFile(GatesFile());

    file.EraseGate(1);

    std::string expected = GatesFile();
    expected.erase(expected.find(Dungeon), Dungeon.size());
    EXPECT_EQ(Text(file.Write()), expected);
}

TEST(GateFileTest, DoesNotCheckTheValues)
{
    EXPECT_EQ(ReadFile("7 1 200 1 1 2 2 0 0 -5\r\n").Gates(),
              (std::vector<ServerGate>{{7, 1, 200, 1, 1, 2, 2, 0, 0, -5}}));
}

TEST(GateFileTest, RefusesAGateNumberOutsideTheTable)
{
    EXPECT_TRUE(Refuses("256 1 0 1 1 2 2 0 0 0\r\n"));
    EXPECT_TRUE(Refuses("-1 1 0 1 1 2 2 0 0 0\r\n"));
}

TEST(GateFileTest, RefusesAGateCutShort)
{
    EXPECT_TRUE(Refuses("1 1 0 121 232 123 233 2 0"));
    EXPECT_TRUE(Refuses("1 1 0 121 232 123 233 2 0 x\r\n"));
}

TEST(GateFileTest, RefusesTwoGatesOnALine)
{
    EXPECT_TRUE(Refuses("1 1 0 1 1 2 2 0 0 0 2 1 0 1 1 2 2 0 0 0\r\n"));
}
TEST(GateFileTest, EndsLinesWithCrlfInAFileWithNoLineFeed)
{
    GateFile file = ReadFile("1 1 0 1 1 2 2 0 0 0");

    file.InsertGate(1, {3, 0, 2, 10, 20, 11, 21, 4, 1, 5});

    EXPECT_EQ(Text(file.Write()), "1 1 0 1 1 2 2 0 0 0\r\n3 0 2 10 20 11 21 4 1 5\r\n");
}

TEST(GateFileTest, RestoresAnErasedGate)
{
    GateFile file = ReadFile(GatesFile());
    const std::vector<ServerGate> gates = file.Gates();

    auto row = file.EraseGate(0);
    file.RestoreGate(0, std::move(row));

    EXPECT_EQ(Text(file.Write()), GatesFile());
    EXPECT_EQ(file.Gates(), gates);
}
} // namespace
