#include "ServerData/MonsterTypes.h"

#include "Data/DataError.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::ServerData::MonsterType;
using Client::ServerData::ReadMonsterTypes;

constexpr std::string_view Header = "//Index\tRate\tName\t\t\tLevel\tHP\r\n";
constexpr std::string_view BullFighter =
    "0\t1\t\"Bull Fighter\"\t\t6\t120\t0\t19\t26\t6\t0\t30\t6\t3\t0\t1\t5\t400\t1600\t10\t2\t130"
    "\t10\t5\t0\t0\t0\t0\t0\r\n";
constexpr std::string_view Hound =
    "1\t1\t\"Hound\"\t\t\t9\t160\t0\t25\t35\t9\t0\t45\t9\t3\t0\t1\t5\t400\t1600\t10\t2\t130"
    "\t10\t5\t0\t0\t0\t0\t0\r\n";

std::span<const std::byte> Bytes(std::string_view file)
{
    return std::as_bytes(std::span(file.data(), file.size()));
}

std::string Row(int index, std::string_view name)
{
    std::string row = std::to_string(index) + " 1 " + std::string(name);
    for (int field = 0; field < 25; ++field)
    {
        row += " 0";
    }
    return row + "\r\n";
}

bool Refuses(std::string_view file)
{
    const auto read = ReadMonsterTypes(Bytes(file));
    return !read.HasValue() && read.Error() == DataError::InvalidData;
}

TEST(MonsterTypesTest, ReadsTheIndexAndTheName)
{
    const std::string file = std::string(Header) + std::string(BullFighter) + std::string(Hound) + "end";

    const auto read = ReadMonsterTypes(Bytes(file));

    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().size(), 2U);
    EXPECT_EQ(read.Value()[0].index, 0);
    EXPECT_EQ(read.Value()[0].name, "Bull Fighter");
    EXPECT_EQ(read.Value()[1].index, 1);
    EXPECT_EQ(read.Value()[1].name, "Hound");
}

TEST(MonsterTypesTest, ReadsANameWithoutQuotes)
{
    const auto read = ReadMonsterTypes(Bytes(Row(7, "Spider")));

    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().size(), 1U);
    EXPECT_EQ(read.Value()[0].index, 7);
    EXPECT_EQ(read.Value()[0].name, "Spider");
}

TEST(MonsterTypesTest, RefusesARowCutShort)
{
    std::string row = Row(7, "Spider");
    row.erase(row.size() - 4);

    EXPECT_TRUE(Refuses(row));
}

TEST(MonsterTypesTest, RefusesANameWhereANumberGoes)
{
    EXPECT_TRUE(Refuses(Row(7, "Spider") + Row(8, "Bat").replace(2, 1, "x")));
}

TEST(MonsterTypesTest, RefusesANumberWhereTheNameGoes)
{
    EXPECT_TRUE(Refuses(Row(7, "3")));
}

TEST(MonsterTypesTest, RefusesANameLongerThanTheServersField)
{
    EXPECT_TRUE(ReadMonsterTypes(Bytes(Row(7, "\"Orc Soldier of Doom\""))).HasValue());
    EXPECT_TRUE(Refuses(Row(7, "\"Orc Soldiers of Doom\"")));
}

TEST(MonsterTypesTest, RefusesMoreTypesThanTheServerHolds)
{
    std::string file;
    for (int index = 0; index < 400; ++index)
    {
        file += Row(index, "Spider");
    }
    ASSERT_TRUE(ReadMonsterTypes(Bytes(file)).HasValue());

    EXPECT_TRUE(Refuses(file + Row(400, "Spider")));
}
} // namespace
