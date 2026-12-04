#include "Tables/ItemCode.h"

#include <gtest/gtest.h>

#include <cstdint>

// An item's identity: group * 512 + index, and its model 0x212 further (0x60ff50).
namespace
{
using namespace Client::Tables;

TEST(ItemCodeTest, TheExampleSwords)
{
    EXPECT_EQ(ItemCode(ItemGroup::Swords, 16), 16);
    EXPECT_EQ(ModelOf(16), 0x222);
    EXPECT_EQ(ModelOf(22), 0x228);
}

TEST(ItemCodeTest, TheTwoSpacesOf0x1c15)
{
    EXPECT_EQ(ItemCodes::Rena, 0x1c15);
    EXPECT_EQ(ItemModels::HornOfDinorant, 0x1c15);
    EXPECT_EQ(ItemCodes::HornOfDinorant, 0x1a03);
}

TEST(ItemCodeTest, ModelOfAgreesWithItemModel)
{
    int differences = 0;
    for (std::uint8_t group = 0; group <= static_cast<std::uint8_t>(ItemGroup::Scrolls); ++group)
    {
        for (std::uint16_t index = 0; index < ItemModelsPerGroup; ++index)
        {
            const std::int16_t model = ModelOf(ItemCode(static_cast<ItemGroup>(group), index));
            if (static_cast<std::uint16_t>(model) != ItemModel(group, index))
                ++differences;
        }
    }
    EXPECT_EQ(differences, 0);
}

TEST(ItemCodeTest, AnEmptySlotReadsAsMinusOne)
{
    EXPECT_EQ(SignedItemCode(0xffff), -1);
    EXPECT_EQ(SignedItemCode(0x7fff), 0x7fff);
}

TEST(ItemCodeTest, TheGroupBoundsOfTask1)
{
    EXPECT_EQ(FirstCodeOf(ItemGroup::Staffs), 0xa00);
    EXPECT_EQ(FirstCodeOf(ItemGroup::Shields), 0xc00);
    EXPECT_EQ(FirstCodeOf(ItemGroup::Gloves), 0x1400);
    EXPECT_EQ(FirstCodeOf(ItemGroup::Boots), 0x1600);
    EXPECT_EQ(FirstModelOf(ItemGroup::Staffs), 0xc12);
    EXPECT_EQ(FirstModelOf(ItemGroup::Shields), 0xe12);
    EXPECT_EQ(ItemCodesEnd, FirstCodeOf(ItemGroup::Scrolls) + ItemModelsPerGroup);
}

TEST(ItemCodeTest, AGroupsLastCodeIsTheOneBeforeTheNextGroup)
{
    EXPECT_EQ(LastCodeOf(ItemGroup::Staffs), 0xbff);
    EXPECT_EQ(LastCodeOf(ItemGroup::Boots), 0x17ff);
    EXPECT_EQ(LastCodeOf(ItemGroup::Helpers), FirstCodeOf(ItemGroup::Potions) - 1);
    EXPECT_EQ(LastCodeOf(ItemGroup::Scrolls), ItemCodesEnd - 1);
}
} // namespace
