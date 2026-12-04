#include "Tables/ItemCode.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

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

// Every 16-bit id, read signed (MOVSX) and unsigned (MOVZX).
template <typename Predicate, typename Site> int DifferencesOverEveryId(Predicate predicate, Site site)
{
    int differences = 0;
    for (std::int32_t value = std::numeric_limits<std::int16_t>::min();
         value <= std::numeric_limits<std::uint16_t>::max(); ++value)
    {
        if (predicate(value) != site(value))
            ++differences;
    }
    return differences;
}

std::int32_t EndCodeOf(ItemGroup group)
{
    return FirstCodeOf(group) + ItemModelsPerGroup;
}

std::int32_t EndModelOf(ItemGroup group)
{
    return FirstModelOf(group) + ItemModelsPerGroup;
}

// The two spellings of a group's range at the sites that adopt IsCodeIn and IsModelIn: up to the next group's first
// (half-open), or up to the group's last (closed, Kernel/ItemState.cpp and Player/OwnDamage.cpp).
TEST(ItemCodeTest, IsCodeInHoldsItsGroupAndNothingElse)
{
    for (std::uint8_t index = 0; index <= static_cast<std::uint8_t>(ItemGroup::Scrolls); ++index)
    {
        const auto group = static_cast<ItemGroup>(index);
        const auto isIn = [group](std::int32_t value) { return IsCodeIn(group, value); };
        EXPECT_EQ(DifferencesOverEveryId(isIn, [group](std::int32_t value)
                                         { return value >= FirstCodeOf(group) && value < EndCodeOf(group); }),
                  0)
            << +index;
        EXPECT_EQ(DifferencesOverEveryId(isIn, [group](std::int32_t value)
                                         { return value >= FirstCodeOf(group) && value <= LastCodeOf(group); }),
                  0)
            << +index;
        EXPECT_FALSE(IsCodeIn(group, FirstCodeOf(group) - 1)) << +index;
        EXPECT_TRUE(IsCodeIn(group, FirstCodeOf(group))) << +index;
        EXPECT_TRUE(IsCodeIn(group, EndCodeOf(group) - 1)) << +index;
        EXPECT_FALSE(IsCodeIn(group, EndCodeOf(group))) << +index;
    }
    EXPECT_FALSE(IsCodeIn(ItemGroup::Swords, -1));
}

TEST(ItemCodeTest, IsModelInHoldsItsGroupsModelsAndNothingElse)
{
    for (std::uint8_t index = 0; index <= static_cast<std::uint8_t>(ItemGroup::Scrolls); ++index)
    {
        const auto group = static_cast<ItemGroup>(index);
        EXPECT_EQ(DifferencesOverEveryId([group](std::int32_t value) { return IsModelIn(group, value); },
                                         [group](std::int32_t value)
                                         { return value >= FirstModelOf(group) && value < EndModelOf(group); }),
                  0)
            << +index;
        EXPECT_FALSE(IsModelIn(group, FirstModelOf(group) - 1)) << +index;
        EXPECT_TRUE(IsModelIn(group, FirstModelOf(group))) << +index;
        EXPECT_TRUE(IsModelIn(group, EndModelOf(group) - 1)) << +index;
        EXPECT_FALSE(IsModelIn(group, EndModelOf(group))) << +index;
    }
}

// The left hand's bows: 0x800..0x806, 0x811, 0x814 and 0x815. Half-open up to the Bolts (Hero/HeroAttack.cpp,
// Movement/GameMovement.cpp) or closed up to the Chaos Nature Bow (Player/OwnDamage.cpp, Items/HudItems.cpp,
// Items/InventoryMoves.cpp).
TEST(ItemCodeTest, TheBowsOfTheLeftHand)
{
    const auto halfOpen = [](std::int32_t value)
    {
        return (value >= FirstCodeOf(ItemGroup::Bows) && value < ItemCodes::Bolt) || value == ItemCodes::CelestialBow ||
               value == ItemCodes::ArrowViperBow || value == ItemCodes::SylphWindBow;
    };
    const auto closed = [](std::int32_t value)
    {
        return (value >= FirstCodeOf(ItemGroup::Bows) && value <= ItemCodes::ChaosNatureBow) ||
               value == ItemCodes::CelestialBow || value == ItemCodes::ArrowViperBow ||
               value == ItemCodes::SylphWindBow;
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsBowCode, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsBowCode, closed), 0);
    for (const std::int32_t bow : {0x800, 0x806, 0x811, 0x814, 0x815})
        EXPECT_TRUE(IsBowCode(bow)) << bow;
    for (const std::int32_t other : {-1, 0x7ff, 0x807, 0x80f, 0x810, 0x812, 0x816, 0x9ff, 0xa00})
        EXPECT_FALSE(IsBowCode(other)) << other;
}

// The same bows, as models: half-open (Skills/In/SkillReplies.cpp, Skills/Skill55faa0.cpp, Combat/ActorCombat.cpp,
// Actors/ActorActions.cpp, Actors/ActorWalk.cpp, Actors/Drawing/GameHanging.cpp) or closed
// (Skills/HeroSkillsElf.cpp).
TEST(ItemCodeTest, TheBowsOfTheLeftHandAsModels)
{
    const auto halfOpen = [](std::int32_t value)
    {
        return (value >= FirstModelOf(ItemGroup::Bows) && value < ItemModels::Bolt) ||
               value == ItemModels::CelestialBow || value == ItemModels::ArrowViperBow ||
               value == ItemModels::SylphWindBow;
    };
    const auto closed = [](std::int32_t value)
    {
        return (value >= FirstModelOf(ItemGroup::Bows) && value <= ItemModels::ChaosNatureBow) ||
               value == ItemModels::CelestialBow || value == ItemModels::ArrowViperBow ||
               value == ItemModels::SylphWindBow;
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsBowModel, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsBowModel, closed), 0);
    EXPECT_TRUE(IsBowModel(0xa12));
    EXPECT_FALSE(IsBowModel(0xa19));
}

// The right hand's crossbows: 0x808..0x80e, 0x810 and 0x812..0x9ff. Half-open (Hero/HeroAttack.cpp), closed
// (Player/OwnDamage.cpp) or with 0x811 left out as a range of its own (Items/InventoryMoves.cpp).
TEST(ItemCodeTest, TheCrossbowsOfTheRightHand)
{
    const auto halfOpen = [](std::int32_t value)
    {
        return (value >= ItemCodes::Crossbow && value < ItemCodes::Arrow) || value == ItemCodes::SaintCrossbow ||
               (value >= ItemCodes::DivineCrossbowOfArchangel && value < FirstCodeOf(ItemGroup::Staffs));
    };
    const auto closed = [](std::int32_t value)
    {
        return (value >= ItemCodes::Crossbow && value <= ItemCodes::AquaGoldCrossbow) ||
               value == ItemCodes::SaintCrossbow ||
               (value >= ItemCodes::DivineCrossbowOfArchangel && value <= LastCodeOf(ItemGroup::Bows));
    };
    const auto withoutTheCelestialBow = [](std::int32_t value)
    {
        return (value >= ItemCodes::Crossbow && value <= ItemCodes::AquaGoldCrossbow) ||
               value == ItemCodes::SaintCrossbow ||
               (value >= ItemCodes::CelestialBow + 1 && value <= LastCodeOf(ItemGroup::Bows));
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowCode, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowCode, closed), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowCode, withoutTheCelestialBow), 0);
    for (const std::int32_t crossbow : {0x808, 0x80e, 0x810, 0x812, 0x9ff})
        EXPECT_TRUE(IsCrossbowCode(crossbow)) << crossbow;
    for (const std::int32_t other : {-1, 0x807, 0x80f, 0x811, 0xa00})
        EXPECT_FALSE(IsCrossbowCode(other)) << other;
}

// The same crossbows, as models: half-open (Skills/In/SkillReplies.cpp, Skills/Skill55faa0.cpp,
// Combat/ActorCombat.cpp, Actors/ActorActions.cpp, Actors/ActorWalk.cpp), or with the Saint Crossbow as a range of
// one (Actors/Drawing/GameHanging.cpp).
TEST(ItemCodeTest, TheCrossbowsOfTheRightHandAsModels)
{
    const auto halfOpen = [](std::int32_t value)
    {
        return (value >= ItemModels::Crossbow && value < ItemModels::Arrow) || value == ItemModels::SaintCrossbow ||
               (value >= ItemModels::DivineCrossbowOfArchangel && value < FirstModelOf(ItemGroup::Staffs));
    };
    const auto saintAsARange = [](std::int32_t value)
    {
        return (value >= ItemModels::Crossbow && value < ItemModels::Arrow) ||
               (value >= ItemModels::SaintCrossbow && value < ItemModels::CelestialBow) ||
               (value >= ItemModels::DivineCrossbowOfArchangel && value < FirstModelOf(ItemGroup::Staffs));
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowModel, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowModel, saintAsARange), 0);
    EXPECT_TRUE(IsCrossbowModel(0xa1a));
    EXPECT_FALSE(IsCrossbowModel(0xa23));
}

// The older checks take every item of the group from the Crossbow on but the Arrows, the Celestial Bow (0x811) too:
// closed (Items/HudItems.cpp, Items/InventoryMoves.cpp) or half-open (Movement/GameMovement.cpp).
TEST(ItemCodeTest, TheCrossbowsAndTheLaterBowsOfTheOlderChecks)
{
    const auto closed = [](std::int32_t value)
    {
        return (value >= ItemCodes::Crossbow && value <= ItemCodes::AquaGoldCrossbow) ||
               (value >= ItemCodes::SaintCrossbow && value <= LastCodeOf(ItemGroup::Bows));
    };
    const auto halfOpen = [](std::int32_t value)
    {
        return (value >= ItemCodes::Crossbow && value < ItemCodes::Arrow) ||
               (value >= ItemCodes::SaintCrossbow && value < FirstCodeOf(ItemGroup::Staffs));
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowOrLaterCode, closed), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowOrLaterCode, halfOpen), 0);
    EXPECT_TRUE(IsCrossbowOrLaterCode(0x811));
    EXPECT_FALSE(IsCrossbowOrLaterCode(0x80f));
}

// As models (Skills/HeroSkillsElf.cpp): 0xa1a..0xa20 and 0xa22..0xc11.
TEST(ItemCodeTest, TheCrossbowsAndTheLaterBowsOfTheOlderChecksAsModels)
{
    const auto closed = [](std::int32_t value)
    {
        return (value >= ItemModels::Crossbow && value <= ItemModels::AquaGoldCrossbow) ||
               (value >= ItemModels::SaintCrossbow && value <= FirstModelOf(ItemGroup::Staffs) - 1);
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsCrossbowOrLaterModel, closed), 0);
}
// The Divine weapons of Archangel, as Kernel/ItemState.cpp, Npc/NpcWindowSteps.cpp, Items/HudItems.cpp and the
// tooltips list them.
TEST(ItemCodeTest, TheFourDivineWeaponsOfArchangel)
{
    const auto listed = [](std::int32_t value)
    {
        return value == ItemCodes::DivineSwordOfArchangel || value == ItemCodes::DivineCrossbowOfArchangel ||
               value == ItemCodes::DivineStaffOfArchangel || value == ItemCodes::DivineScepterOfArchangel;
    };
    EXPECT_EQ(DifferencesOverEveryId(&IsArchangelWeaponCode, listed), 0);
    EXPECT_EQ(DifferencesOverEveryId(&IsArchangelWeaponModel,
                                     [&listed](std::int32_t value) { return listed(value - FirstItemModel); }),
              0);
    EXPECT_TRUE(IsArchangelWeaponCode(0x13));
    EXPECT_TRUE(IsArchangelWeaponModel(0x225));
    EXPECT_FALSE(IsArchangelWeaponCode(0x225));
}

// 0x608423..0x6085b8 and the statue's and the event's hangings: the Absolute Weapon's three forms by its level.
TEST(ItemCodeTest, TheAbsoluteWeaponsThreeForms)
{
    EXPECT_EQ(AbsoluteWeaponModels[0], ItemModels::DivineStaffOfArchangel);
    EXPECT_EQ(AbsoluteWeaponModels[1], ItemModels::DivineSwordOfArchangel);
    EXPECT_EQ(AbsoluteWeaponModels[2], ItemModels::DivineCrossbowOfArchangel);
    EXPECT_EQ(AbsoluteWeaponModels.size(), 3u);
}
} // namespace
