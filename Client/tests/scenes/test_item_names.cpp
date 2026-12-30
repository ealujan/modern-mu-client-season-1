#include "Items/ItemNames.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemTable.h"
#include "Tables/TextTable.h"
#include "Monsters/NpcNames.h"
#include "support/ItemFiles.h"
#include "support/RecordedBytes.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// 0x5b1c70, an item's name, with the transformation ring (0x1a0a): the monsters of 0x7681eb8 (NpcName.txt).
namespace
{
using Client::Monsters::NpcName;
using Client::Monsters::NpcNameTable;

constexpr Client::Tables::ItemCode TransformationRing = Client::Tables::ItemCodes::TransformationRing;
constexpr Client::Tables::ItemCode EventTicket = Client::Tables::ItemCodes::Heart;
// The Item.bmd byte that 0x5b1d54 reads from the record.
constexpr std::size_t PrizeOffset = 0x2d;

NpcName Record(std::uint16_t type, std::string_view name)
{
    NpcName record{};
    record.type = type;
    std::ranges::copy(name, record.name.begin());
    return record;
}

class ItemNamesTest : public ::testing::Test
{
protected:
    ItemNamesTest()
    {
        // 7 twice: 0x5b21a6 does not cut at the first one.
        table[3] = Record(7, "Gigante A");
        table[4] = Record(2, "Dragon");
        table[10] = Record(7, "Gigante B");
    }

    Client::Core::Expected<std::string, std::string> Name(std::int32_t level)
    {
        return Client::Items::ItemNameOf(nullptr, &texts, &table, TransformationRing, level);
    }

    NpcNameTable table = NpcNameTable(Client::Monsters::NpcNameCount);
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{103, "Anillo"}});
};

// 0x5b21a6..0x5b21ef: the level's monster in 0x6c9338 (2, 7, 14, 8, 9 and 41 from 0 to 5) and, for each record of
// 0x7681eb8 with that type, sprintf(buffer, "%s %s", its name, the 103): the last one stays.
TEST_F(ItemNamesTest, TheTransformationRingTakesTheLastMonsterOfItsLevel)
{
    const auto giant = Name(1);
    ASSERT_TRUE(giant.HasValue()) << giant.Error();
    EXPECT_EQ(giant.Value(), "Gigante B Anillo");
    const auto dragon = Name(0);
    ASSERT_TRUE(dragon.HasValue()) << dragon.Error();
    EXPECT_EQ(dragon.Value(), "Dragon Anillo");
}

// Without a record of the monster (level 2's 14) it does not write the buffer: empty, like the others ItemNameOf does
// not write.
TEST_F(ItemNamesTest, TheTransformationRingWithoutItsMonsterLeavesTheBuffer)
{
    const auto name = Name(2);
    ASSERT_TRUE(name.HasValue()) << name.Error();
    EXPECT_EQ(name.Value(), "");
    EXPECT_FALSE(Client::Items::ItemNameIsWritten(TransformationRing, 2, &table));
}

// From 6, 0x6c9338 + level · 4 reads past the six rings, into the ticket's prizes (0x6c9350). MuRet gives no monster
// there (07 Q-C1822): the ring has no name, even with records of type 0, which the original's 11 to 15 would name.
TEST_F(ItemNamesTest, TheTransformationRingPastTheSixRingsHasNoName)
{
    table[20] = Record(0, "Cero");
    for (const std::int32_t level : {6, 10, 11, 15})
    {
        SCOPED_TRACE(level);
        const auto name = Name(level);
        ASSERT_TRUE(name.HasValue()) << name.Error();
        EXPECT_EQ(name.Value(), "");
        EXPECT_FALSE(Client::Items::ItemNameIsWritten(TransformationRing, level, &table));
    }
}

// The record's name is in the data's code page: it is read as UTF-8, with the table's encoding.
TEST(ItemNamesRecordTest, TheNameIsReadInTheTablesEncoding)
{
    std::array<std::byte, Client::Tables::ItemRecordSize> record{};
    record[0] = std::byte{0xe9};
    Client::Tables::ItemTable items = Client::Tests::ItemTableWithRecord(1, record);
    items.SetNameEncoding(Client::Core::TextEncoding::Windows1251);

    const auto name = Client::Items::ItemNameOf(&items, nullptr, nullptr, Client::Tables::ItemCode{1}, 0);

    ASSERT_TRUE(name.HasValue()) << name.Error();
    EXPECT_EQ(name.Value(), "й");
}

// 0x5b1d52..0x5b1d6e: the level 2 0x1c0c (the ticket), sprintf(buffer, "%s" (0x6c98f0), 0x6c9350 + Item.bmd+0x2d ·
// 100): the prize among the ten 100-byte ones of the .data, in Korean (EUC-KR), a letter for each byte. 4 is "256M 램".
TEST(ItemNamesTicketTest, TheTicketOfLevelTwoNamesThePrizeOfItsRecord)
{
    const Client::Tables::ItemTable items = Client::Tests::ItemTableOf(
        {}, {{.type = Client::Tables::Word(EventTicket), .offset = PrizeOffset, .value = 4}});
    const auto name = Client::Items::ItemNameOf(&items, nullptr, nullptr, EventTicket, 2);
    ASSERT_TRUE(name.HasValue()) << name.Error();
    EXPECT_EQ(name.Value(), Client::Tests::OfRecordedBytes("256M \xb7\xa5"));
}

// 0x6c9350..0x6c9737: the ten prizes with the lengths of c32bbd5f's .data (up to its '\0'), and 0 whole.
TEST(ItemNamesTicketTest, TheTenPrizesAreTheBytesOfTheData)
{
    constexpr std::array<std::size_t, 10> Lengths{18, 14, 12, 30, 7, 17, 16, 9, 8, 20};
    for (std::uint32_t i = 0; i < Lengths.size(); ++i)
        EXPECT_EQ(Client::Items::EventTicketPrizeOf(i).size(), Lengths[i]) << i;
    EXPECT_EQ(Client::Items::EventTicketPrizeOf(0),
              std::string_view("\xc8\xf7\xb5\xf9\xc5\xa9 \xb0\xed\xc7\xe2 \xbf\xa9\xc7\xe0\xb1\xc7"));
    EXPECT_EQ(Client::Items::EventTicketPrizeOf(1), std::string_view("\xc6\xe6\xc6\xbc\xbe\xf6"
                                                                     "4 \xc4\xc4\xc7\xbb\xc5\xcd"));
}

// From 10, 0x6c9350 + i · 100 reads past the table, into the variables the compiler put after it (format strings,
// file names, globals). MuRet names nothing instead (07 Q-C1823). Without Item.bmd, it cuts.
TEST(ItemNamesTicketTest, TheTicketPastTheTenPrizesHasNoName)
{
    EXPECT_EQ(Client::Items::EventTicketPrizeOf(10), "");
    EXPECT_EQ(Client::Items::EventTicketPrizeOf(255), "");
    const Client::Tables::ItemTable items = Client::Tests::ItemTableOf(
        {}, {{.type = Client::Tables::Word(EventTicket), .offset = PrizeOffset, .value = 10}});
    const auto outside = Client::Items::ItemNameOf(&items, nullptr, nullptr, EventTicket, 2);
    ASSERT_TRUE(outside.HasValue()) << outside.Error();
    EXPECT_EQ(outside.Value(), "");
    const auto unloaded = Client::Items::ItemNameOf(nullptr, nullptr, nullptr, EventTicket, 2);
    ASSERT_FALSE(unloaded.HasValue());
    EXPECT_NE(unloaded.Error().find("0x5b1c76"), std::string::npos) << unloaded.Error();
}

// Without the 0x7681eb8 table, it cuts.
TEST_F(ItemNamesTest, TheTransformationRingNeedsTheMonsterTable)
{
    const auto name = Client::Items::ItemNameOf(nullptr, &texts, nullptr, TransformationRing, 1);
    ASSERT_FALSE(name.HasValue());
    EXPECT_NE(name.Error().find("0x5b21a6"), std::string::npos) << name.Error();
}
} // namespace
