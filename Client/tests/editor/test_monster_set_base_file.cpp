#include "ServerData/MonsterSetBaseFile.h"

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
using Client::ServerData::MonsterSetBaseFile;
using Client::ServerData::MonsterSpawn;

constexpr std::string_view Marlon = " 229 0 0 127 88 3 //Marlon\r\n";
constexpr std::string_view Spirit = " 233 0 1 130 127 -1 //Spirit\r\n";

std::string SpawnsFile()
{
    return std::string("// spawns\r\n") + "\r\n" + "0\r\n" + std::string(Marlon) + std::string(Spirit) + "end\r\n" +
           "1\r\n" + "\t3 1 30 100 100 120 120 1 5 // area\r\n" + "end\r\n";
}

std::span<const std::byte> Bytes(std::string_view file)
{
    return std::as_bytes(std::span(file.data(), file.size()));
}

std::string Text(const std::vector<std::byte>& bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

MonsterSetBaseFile ReadFile(std::string_view file)
{
    auto read = MonsterSetBaseFile::Read(Bytes(file));
    if (!read.HasValue())
    {
        ADD_FAILURE() << "refused: " << file;
        return MonsterSetBaseFile::Read({}).Value();
    }
    return std::move(read).Value();
}

std::string Replaced(std::string file, std::string_view from, std::string_view to)
{
    const std::size_t at = file.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    return file.replace(at, from.size(), to);
}

bool Refuses(std::string_view file)
{
    const auto read = MonsterSetBaseFile::Read(Bytes(file));
    return !read.HasValue() && read.Error() == DataError::InvalidData;
}

constexpr MonsterSpawn NewSpawn{.type = 1, .map = 0, .distance = 2, .x = 10, .y = 20, .direction = 4};

TEST(MonsterSetBaseFileTest, ReadsTheSectionsAndTheirSpawns)
{
    const MonsterSetBaseFile file = ReadFile(SpawnsFile());

    ASSERT_EQ(file.Sections().size(), 2U);
    EXPECT_EQ(file.Sections()[0].arrangement, 0);
    EXPECT_EQ(file.Sections()[0].spawns,
              (std::vector<MonsterSpawn>{{.type = 229, .map = 0, .distance = 0, .x = 127, .y = 88, .direction = 3},
                                         {.type = 233, .map = 0, .distance = 1, .x = 130, .y = 127, .direction = -1}}));
    EXPECT_EQ(file.Sections()[1].arrangement, 1);
    EXPECT_EQ(file.Sections()[1].spawns, (std::vector<MonsterSpawn>{{.type = 3,
                                                                     .map = 1,
                                                                     .distance = 30,
                                                                     .x = 100,
                                                                     .y = 100,
                                                                     .x2 = 120,
                                                                     .y2 = 120,
                                                                     .direction = 1,
                                                                     .count = 5}}));
}

TEST(MonsterSetBaseFileTest, KeepsEveryLineItDoesNotRead)
{
    const std::string original = SpawnsFile();

    EXPECT_EQ(Text(ReadFile(original).Write()), original);
}

TEST(MonsterSetBaseFileTest, SkipsWhatIsNotASection)
{
    const std::string original = "# names\r\n0\r\nend\r\n";

    const MonsterSetBaseFile file = ReadFile(original);

    EXPECT_EQ(file.Sections().size(), 1U);
    EXPECT_EQ(Text(file.Write()), original);
}

TEST(MonsterSetBaseFileTest, ChangesOnlyTheEditedNumber)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());
    MonsterSpawn spawn = file.Sections()[0].spawns[0];
    spawn.x = 1270;

    file.SetSpawn(0, 0, spawn);

    EXPECT_EQ(Text(file.Write()), Replaced(SpawnsFile(), Marlon, " 229 0 0 1270 88 3 //Marlon\r\n"));
}

TEST(MonsterSetBaseFileTest, KeepsADirectionOfMinusOne)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());
    MonsterSpawn spawn = file.Sections()[0].spawns[1];
    ASSERT_EQ(spawn.direction, -1);
    spawn.x = 131;

    file.SetSpawn(0, 1, spawn);

    EXPECT_EQ(Text(file.Write()), Replaced(SpawnsFile(), Spirit, " 233 0 1 131 127 -1 //Spirit\r\n"));
}

TEST(MonsterSetBaseFileTest, AddsARowAfterTheSectionsOpening)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());

    file.InsertSpawn(0, 0, NewSpawn);

    const std::string written = Text(file.Write());
    EXPECT_EQ(written, Replaced(SpawnsFile(), "0\r\n", "0\r\n 1 0 2 10 20 4\r\n"));
    EXPECT_EQ(ReadFile(written).Sections()[0].spawns.front(), NewSpawn);
}

TEST(MonsterSetBaseFileTest, AddsARowToAnEmptySection)
{
    MonsterSetBaseFile file = ReadFile("0\r\nend\r\n");

    file.InsertSpawn(0, 0, NewSpawn);

    EXPECT_EQ(Text(file.Write()), "0\r\n1 0 2 10 20 4\r\nend\r\n");
}

TEST(MonsterSetBaseFileTest, RemovesTheLastRowOfASection)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());

    file.EraseSpawn(0, 1);

    EXPECT_EQ(Text(file.Write()), Replaced(SpawnsFile(), Spirit, ""));
}

TEST(MonsterSetBaseFileTest, RefusesASectionWithNoEnd)
{
    EXPECT_TRUE(Refuses("0\r\n 229 0 0 127 88 3\r\n"));
}

TEST(MonsterSetBaseFileTest, RefusesARowCutByTheEnd)
{
    EXPECT_TRUE(Refuses("0\r\n 229 0 0 127"));
}

TEST(MonsterSetBaseFileTest, RefusesANameWhereANumberGoes)
{
    EXPECT_TRUE(Refuses("0\r\n 229 0 zero 127 88 3\r\nend\r\n"));
    EXPECT_TRUE(Refuses("0\r\n 229 0 0 127 88\r\nend\r\n"));
}

TEST(MonsterSetBaseFileTest, RefusesTwoRowsOnALine)
{
    EXPECT_TRUE(Refuses("0\r\n 229 0 0 127 88 3 229 0 0 143 128 3\r\nend\r\n"));
}

TEST(MonsterSetBaseFileTest, RefusesAnOpeningThatSharesItsLine)
{
    EXPECT_TRUE(Refuses("0 229 0 0 127 88 3\r\nend\r\n"));
    EXPECT_TRUE(Refuses("0 end\r\n"));
}
TEST(MonsterSetBaseFileTest, ReplacesARowItRemoved)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());

    file.EraseSpawn(0, 0);
    file.InsertSpawn(0, 0, NewSpawn);

    EXPECT_EQ(Text(file.Write()), Replaced(SpawnsFile(), Marlon, " 1 0 2 10 20 4\r\n"));
}

TEST(MonsterSetBaseFileTest, AddsTwoRowsInARow)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());
    MonsterSpawn second = NewSpawn;
    second.type = 2;

    file.InsertSpawn(0, 2, NewSpawn);
    file.InsertSpawn(0, 3, second);

    EXPECT_EQ(Text(file.Write()),
              Replaced(SpawnsFile(), Spirit, std::string(Spirit) + " 1 0 2 10 20 4\r\n 2 0 2 10 20 4\r\n"));
}

TEST(MonsterSetBaseFileTest, EmptiesASectionAndAddsARow)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());

    file.EraseSpawn(0, 1);
    file.EraseSpawn(0, 0);
    file.InsertSpawn(0, 0, NewSpawn);

    EXPECT_EQ(Text(file.Write()),
              Replaced(SpawnsFile(), std::string(Marlon) + std::string(Spirit), "1 0 2 10 20 4\r\n"));
}

TEST(MonsterSetBaseFileTest, AddsARowNextToAnEditedSection)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());
    MonsterSpawn area = file.Sections()[1].spawns[0];
    area.x = 101;

    file.SetSpawn(1, 0, area);
    file.InsertSpawn(0, 2, NewSpawn);

    const std::string expected = Replaced(SpawnsFile(), Spirit, std::string(Spirit) + " 1 0 2 10 20 4\r\n");
    EXPECT_EQ(Text(file.Write()), Replaced(expected, " 30 100 100 ", " 30 101 100 "));
}

TEST(MonsterSetBaseFileTest, UsesTheFilesLineFeeds)
{
    MonsterSetBaseFile file = ReadFile("0\n 229 0 0 127 88 3 //Marlon\nend\n");

    file.InsertSpawn(0, 1, NewSpawn);

    EXPECT_EQ(Text(file.Write()), "0\n 229 0 0 127 88 3 //Marlon\n 1 0 2 10 20 4\nend\n");
}

TEST(MonsterSetBaseFileTest, KeepsAnEndWithNoLineEnding)
{
    const std::string original = "0\r\n 229 0 0 127 88 3\r\nend";
    MonsterSetBaseFile file = ReadFile(original);
    ASSERT_EQ(Text(file.Write()), original);

    file.InsertSpawn(0, 1, NewSpawn);

    EXPECT_EQ(Text(file.Write()), "0\r\n 229 0 0 127 88 3\r\n 1 0 2 10 20 4\r\nend");
}

TEST(MonsterSetBaseFileTest, WidensADirectionOfMinusOneTo255)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());
    MonsterSpawn spawn = file.Sections()[0].spawns[1];
    spawn.direction = 255;

    file.SetSpawn(0, 1, spawn);

    EXPECT_EQ(Text(file.Write()), Replaced(SpawnsFile(), Spirit, " 233 0 1 130 127 255 //Spirit\r\n"));
}

TEST(MonsterSetBaseFileTest, KeepsATypeAbove255)
{
    const std::string original = "0\r\n 300 0 0 1 1 0\r\nend\r\n";

    const MonsterSetBaseFile file = ReadFile(original);

    EXPECT_EQ(file.Sections()[0].spawns[0].type, 300);
    EXPECT_EQ(Text(file.Write()), original);
}

TEST(MonsterSetBaseFileTest, RestoresAnErasedSpawn)
{
    MonsterSetBaseFile file = ReadFile(SpawnsFile());
    const auto sections = file.Sections();

    auto row = file.EraseSpawn(0, 0);
    file.RestoreSpawn(0, 0, std::move(row));

    EXPECT_EQ(Text(file.Write()), SpawnsFile());
    EXPECT_EQ(file.Sections(), sections);
}
} // namespace
