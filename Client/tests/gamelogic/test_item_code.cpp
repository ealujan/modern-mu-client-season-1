#include "Models/ModelId.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <type_traits>

// An item's identity: group * 512 + index, and its model 0x212 further (0x60ff50). Both are opaque (ADR 0031).
namespace
{
using namespace Client::Tables;

template <typename A, typename B>
concept ComparesWith = requires(A a, B b) {
    a == b;
    a < b;
};

static_assert(!std::is_convertible_v<ItemCode, std::int32_t>);
static_assert(!std::is_convertible_v<std::int32_t, ItemCode>);
static_assert(!std::is_convertible_v<ModelSlot, std::int32_t>);
static_assert(!std::is_convertible_v<std::int32_t, ModelSlot>);
static_assert(!std::is_convertible_v<ItemCode, ModelSlot>);
static_assert(!std::is_convertible_v<ModelSlot, ItemCode>);
static_assert(ComparesWith<ItemCode, ItemCode>);
static_assert(ComparesWith<ModelSlot, ModelSlot>);
static_assert(!ComparesWith<ItemCode, ModelSlot>);
static_assert(!ComparesWith<ItemCode, std::int32_t>);
static_assert(!ComparesWith<ModelSlot, std::int32_t>);

ItemCode Offset(ItemCode code, std::int32_t steps)
{
    return ItemCode{Number(code) + steps};
}

ModelSlot Offset(ModelSlot slot, std::int32_t steps)
{
    return ModelSlot{Number(slot) + steps};
}

ItemCode EndCodeOf(ItemGroup group)
{
    return Offset(FirstCodeOf(group), ItemModelsPerGroup);
}

ModelSlot EndModelOf(ItemGroup group)
{
    return Offset(FirstModelOf(group), ItemModelsPerGroup);
}

// Every 16-bit word, read signed (MOVSX) and unsigned (MOVZX).
template <typename Id, typename Predicate, typename Site> int DifferencesOverEveryWord(Predicate predicate, Site site)
{
    int differences = 0;
    for (std::int32_t value = std::numeric_limits<std::int16_t>::min();
         value <= std::numeric_limits<std::uint16_t>::max(); ++value)
    {
        if (predicate(Id{value}) != site(Id{value}))
            ++differences;
    }
    return differences;
}

TEST(ItemCodeTest, TheExampleSwords)
{
    EXPECT_EQ(ItemCodeOf(ItemGroup::Swords, 16), ItemCode{16});
    EXPECT_EQ(ModelOf(ItemCode{16}), ModelSlot{0x222});
    EXPECT_EQ(ModelOf(ItemCode{22}), ModelSlot{0x228});
}

TEST(ItemCodeTest, TheTwoSpacesOf0x1c15)
{
    EXPECT_EQ(Number(ItemCodes::Rena), 0x1c15);
    EXPECT_EQ(Number(ItemModels::HornOfDinorant), 0x1c15);
    EXPECT_EQ(ItemCodes::HornOfDinorant, ItemCode{0x1a03});
}

TEST(ItemCodeTest, TheBridgesAgreeWithItemModelOverEveryGroupAndIndex)
{
    int differences = 0;
    for (std::uint8_t group = 0; group <= static_cast<std::uint8_t>(ItemGroup::Scrolls); ++group)
    {
        for (std::uint16_t index = 0; index < ItemModelsPerGroup; ++index)
        {
            const ItemCode code = ItemCodeOf(static_cast<ItemGroup>(group), index);
            const ModelSlot model = ModelOf(code);
            if (Word(model) != ItemModel(group, index) || ItemCodeOfModel(model) != code ||
                Number(code) != group * ItemModelsPerGroup + index)
                ++differences;
        }
    }
    EXPECT_EQ(differences, 0);
}

// ModelOf adds in 32 bits, as the original's ADD on the extended register: no word wraps past 0x7fff.
TEST(ItemCodeTest, ModelOfDoesNotWrapTheWord)
{
    EXPECT_EQ(Number(ModelOf(ItemCode{0x7fff})), 0x7fff + 0x212);
    EXPECT_EQ(Number(ModelOf(SignedNoItem)), 0x211);
    EXPECT_EQ(ItemCodeOfModel(SignedNoModel), ItemCode{-1 - 0x212});
}

TEST(ItemCodeTest, AnEmptySlotReadsAsMinusOneWithTheSignAnd0xffffWithout)
{
    EXPECT_EQ(SignedItemCode(0xffff), SignedNoItem);
    EXPECT_EQ(ItemCode{std::uint16_t{0xffff}}, NoItem);
    EXPECT_EQ(SignedItemCode(0x7fff), ItemCode{0x7fff});
    EXPECT_EQ(Number(SignedNoItem), -1);
    EXPECT_EQ(SignedModelSlot(0xffff), SignedNoModel);
    EXPECT_EQ(ModelSlot{std::uint16_t{0xffff}}, NoModel);
    EXPECT_EQ(Number(SignedNoModel), -1);
    EXPECT_EQ(Number(NoModel), 0xffff);
}

// Every stored word survives both readings and goes back to the same word, signed or not.
TEST(ItemCodeTest, EveryStoredWordGoesBackAsItWasRead)
{
    int differences = 0;
    for (std::uint32_t value = 0; value <= std::numeric_limits<std::uint16_t>::max(); ++value)
    {
        const auto word = static_cast<std::uint16_t>(value);
        const auto signedWord = static_cast<std::int16_t>(word);
        if (Word(ItemCode{word}) != word || Word(SignedItemCode(word)) != word ||
            SignedWord(SignedItemCode(word)) != signedWord || Number(SignedItemCode(word)) != signedWord ||
            Number(ItemCode{word}) != word)
            ++differences;
        if (Word(ModelSlot{word}) != word || Word(SignedModelSlot(word)) != word ||
            SignedWord(SignedModelSlot(word)) != signedWord || Number(SignedModelSlot(word)) != signedWord ||
            ModelIdOf(SignedModelSlot(word)) != Client::Models::ModelId{word})
            ++differences;
    }
    EXPECT_EQ(differences, 0);
}

TEST(ItemCodeTest, InClosedRangeTakesBothEnds)
{
    const ItemCode first{5};
    const ItemCode last{7};
    EXPECT_FALSE(InClosedRange(ItemCode{4}, first, last));
    EXPECT_TRUE(InClosedRange(ItemCode{5}, first, last));
    EXPECT_TRUE(InClosedRange(ItemCode{7}, first, last));
    EXPECT_FALSE(InClosedRange(ItemCode{8}, first, last));
    EXPECT_FALSE(InClosedRange(SignedNoItem, FirstCodeOf(ItemGroup::Swords), LastCodeOf(ItemGroup::Staffs)));
}

TEST(ItemCodeTest, TheGroupBoundsOfTask1)
{
    EXPECT_EQ(FirstCodeOf(ItemGroup::Staffs), ItemCode{0xa00});
    EXPECT_EQ(FirstCodeOf(ItemGroup::Shields), ItemCode{0xc00});
    EXPECT_EQ(FirstCodeOf(ItemGroup::Gloves), ItemCode{0x1400});
    EXPECT_EQ(FirstCodeOf(ItemGroup::Boots), ItemCode{0x1600});
    EXPECT_EQ(FirstModelOf(ItemGroup::Staffs), ModelSlot{0xc12});
    EXPECT_EQ(FirstModelOf(ItemGroup::Shields), ModelSlot{0xe12});
    EXPECT_EQ(ItemCodesEnd, EndCodeOf(ItemGroup::Scrolls));
}

TEST(ItemCodeTest, AGroupsLastCodeIsTheOneBeforeTheNextGroup)
{
    EXPECT_EQ(LastCodeOf(ItemGroup::Staffs), ItemCode{0xbff});
    EXPECT_EQ(LastCodeOf(ItemGroup::Boots), ItemCode{0x17ff});
    EXPECT_EQ(LastCodeOf(ItemGroup::Helpers), Offset(FirstCodeOf(ItemGroup::Potions), -1));
    EXPECT_EQ(LastCodeOf(ItemGroup::Scrolls), Offset(ItemCodesEnd, -1));
}

// The two spellings of a group's range at the sites that adopt IsCodeIn and IsModelIn: up to the next group's first
// (half-open), or up to the group's last (closed, Kernel/ItemState.cpp and Player/OwnDamage.cpp).
TEST(ItemCodeTest, IsCodeInHoldsItsGroupAndNothingElse)
{
    for (std::uint8_t index = 0; index <= static_cast<std::uint8_t>(ItemGroup::Scrolls); ++index)
    {
        const auto group = static_cast<ItemGroup>(index);
        const auto isIn = [group](ItemCode value) { return IsCodeIn(group, value); };
        EXPECT_EQ(
            DifferencesOverEveryWord<ItemCode>(isIn, [group](ItemCode value)
                                               { return value >= FirstCodeOf(group) && value < EndCodeOf(group); }),
            0)
            << +index;
        EXPECT_EQ(
            DifferencesOverEveryWord<ItemCode>(isIn, [group](ItemCode value)
                                               { return InClosedRange(value, FirstCodeOf(group), LastCodeOf(group)); }),
            0)
            << +index;
        EXPECT_FALSE(IsCodeIn(group, Offset(FirstCodeOf(group), -1))) << +index;
        EXPECT_TRUE(IsCodeIn(group, FirstCodeOf(group))) << +index;
        EXPECT_TRUE(IsCodeIn(group, Offset(EndCodeOf(group), -1))) << +index;
        EXPECT_FALSE(IsCodeIn(group, EndCodeOf(group))) << +index;
    }
    EXPECT_FALSE(IsCodeIn(ItemGroup::Swords, SignedNoItem));
}

TEST(ItemCodeTest, IsModelInHoldsItsGroupsModelsAndNothingElse)
{
    for (std::uint8_t index = 0; index <= static_cast<std::uint8_t>(ItemGroup::Scrolls); ++index)
    {
        const auto group = static_cast<ItemGroup>(index);
        EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(
                      [group](ModelSlot value) { return IsModelIn(group, value); },
                      [group](ModelSlot value) { return value >= FirstModelOf(group) && value < EndModelOf(group); }),
                  0)
            << +index;
        EXPECT_FALSE(IsModelIn(group, Offset(FirstModelOf(group), -1))) << +index;
        EXPECT_TRUE(IsModelIn(group, FirstModelOf(group))) << +index;
        EXPECT_TRUE(IsModelIn(group, Offset(EndModelOf(group), -1))) << +index;
        EXPECT_FALSE(IsModelIn(group, EndModelOf(group))) << +index;
    }
}

// The left hand's bows: 0x800..0x806, 0x811, 0x814 and 0x815. Half-open up to the Bolts (Hero/HeroAttack.cpp,
// Movement/GameMovement.cpp) or closed up to the Chaos Nature Bow (Player/OwnDamage.cpp, Items/HudItems.cpp,
// Items/InventoryMoves.cpp).
TEST(ItemCodeTest, TheBowsOfTheLeftHand)
{
    const auto halfOpen = [](ItemCode value)
    {
        return (value >= FirstCodeOf(ItemGroup::Bows) && value < ItemCodes::Bolt) || value == ItemCodes::CelestialBow ||
               value == ItemCodes::ArrowViperBow || value == ItemCodes::SylphWindBow;
    };
    const auto closed = [](ItemCode value)
    {
        return InClosedRange(value, FirstCodeOf(ItemGroup::Bows), ItemCodes::ChaosNatureBow) ||
               value == ItemCodes::CelestialBow || value == ItemCodes::ArrowViperBow ||
               value == ItemCodes::SylphWindBow;
    };
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsBowCode, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsBowCode, closed), 0);
    for (const std::int32_t bow : {0x800, 0x806, 0x811, 0x814, 0x815})
        EXPECT_TRUE(IsBowCode(ItemCode{bow})) << bow;
    for (const std::int32_t other : {-1, 0x7ff, 0x807, 0x80f, 0x810, 0x812, 0x816, 0x9ff, 0xa00})
        EXPECT_FALSE(IsBowCode(ItemCode{other})) << other;
}

// The same bows, as models: half-open (Skills/In/SkillReplies.cpp, Skills/Skill55faa0.cpp, Combat/ActorCombat.cpp,
// Actors/ActorActions.cpp, Actors/ActorWalk.cpp, Actors/Drawing/GameHanging.cpp) or closed
// (Skills/HeroSkillsElf.cpp).
TEST(ItemCodeTest, TheBowsOfTheLeftHandAsModels)
{
    const auto halfOpen = [](ModelSlot value)
    {
        return (value >= FirstModelOf(ItemGroup::Bows) && value < ItemModels::Bolt) ||
               value == ItemModels::CelestialBow || value == ItemModels::ArrowViperBow ||
               value == ItemModels::SylphWindBow;
    };
    const auto closed = [](ModelSlot value)
    {
        return (value >= FirstModelOf(ItemGroup::Bows) && value <= ItemModels::ChaosNatureBow) ||
               value == ItemModels::CelestialBow || value == ItemModels::ArrowViperBow ||
               value == ItemModels::SylphWindBow;
    };
    EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(&IsBowModel, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(&IsBowModel, closed), 0);
    EXPECT_TRUE(IsBowModel(ModelSlot{0xa12}));
    EXPECT_FALSE(IsBowModel(ModelSlot{0xa19}));
}

// The right hand's crossbows: 0x808..0x80e, 0x810 and 0x812..0x9ff. Half-open (Hero/HeroAttack.cpp), closed
// (Player/OwnDamage.cpp) or with 0x811 left out as a range of its own (Items/InventoryMoves.cpp).
TEST(ItemCodeTest, TheCrossbowsOfTheRightHand)
{
    const auto halfOpen = [](ItemCode value)
    {
        return (value >= ItemCodes::Crossbow && value < ItemCodes::Arrow) || value == ItemCodes::SaintCrossbow ||
               (value >= ItemCodes::DivineCrossbowOfArchangel && value < FirstCodeOf(ItemGroup::Staffs));
    };
    const auto closed = [](ItemCode value)
    {
        return InClosedRange(value, ItemCodes::Crossbow, ItemCodes::AquaGoldCrossbow) ||
               value == ItemCodes::SaintCrossbow ||
               InClosedRange(value, ItemCodes::DivineCrossbowOfArchangel, LastCodeOf(ItemGroup::Bows));
    };
    const auto withoutTheCelestialBow = [](ItemCode value)
    {
        return InClosedRange(value, ItemCodes::Crossbow, ItemCodes::AquaGoldCrossbow) ||
               value == ItemCodes::SaintCrossbow ||
               InClosedRange(value, Offset(ItemCodes::CelestialBow, 1), LastCodeOf(ItemGroup::Bows));
    };
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsCrossbowCode, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsCrossbowCode, closed), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsCrossbowCode, withoutTheCelestialBow), 0);
    for (const std::int32_t crossbow : {0x808, 0x80e, 0x810, 0x812, 0x9ff})
        EXPECT_TRUE(IsCrossbowCode(ItemCode{crossbow})) << crossbow;
    for (const std::int32_t other : {-1, 0x807, 0x80f, 0x811, 0xa00})
        EXPECT_FALSE(IsCrossbowCode(ItemCode{other})) << other;
}

// The same crossbows, as models: half-open (Skills/In/SkillReplies.cpp, Skills/Skill55faa0.cpp,
// Combat/ActorCombat.cpp, Actors/ActorActions.cpp, Actors/ActorWalk.cpp), or with the Saint Crossbow as a range of
// one (Actors/Drawing/GameHanging.cpp).
TEST(ItemCodeTest, TheCrossbowsOfTheRightHandAsModels)
{
    const auto halfOpen = [](ModelSlot value)
    {
        return (value >= ItemModels::Crossbow && value < ItemModels::Arrow) || value == ItemModels::SaintCrossbow ||
               (value >= ItemModels::DivineCrossbowOfArchangel && value < FirstModelOf(ItemGroup::Staffs));
    };
    const auto saintAsARange = [](ModelSlot value)
    {
        return (value >= ItemModels::Crossbow && value < ItemModels::Arrow) ||
               (value >= ItemModels::SaintCrossbow && value < ItemModels::CelestialBow) ||
               (value >= ItemModels::DivineCrossbowOfArchangel && value < FirstModelOf(ItemGroup::Staffs));
    };
    EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(&IsCrossbowModel, halfOpen), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(&IsCrossbowModel, saintAsARange), 0);
    EXPECT_TRUE(IsCrossbowModel(ModelSlot{0xa1a}));
    EXPECT_FALSE(IsCrossbowModel(ModelSlot{0xa23}));
}

// The older checks take every item of the group from the Crossbow on but the Arrows, the Celestial Bow (0x811) too:
// closed (Items/HudItems.cpp, Items/InventoryMoves.cpp) or half-open (Movement/GameMovement.cpp).
TEST(ItemCodeTest, TheCrossbowsAndTheLaterBowsOfTheOlderChecks)
{
    const auto closed = [](ItemCode value)
    {
        return InClosedRange(value, ItemCodes::Crossbow, ItemCodes::AquaGoldCrossbow) ||
               InClosedRange(value, ItemCodes::SaintCrossbow, LastCodeOf(ItemGroup::Bows));
    };
    const auto halfOpen = [](ItemCode value)
    {
        return (value >= ItemCodes::Crossbow && value < ItemCodes::Arrow) ||
               (value >= ItemCodes::SaintCrossbow && value < FirstCodeOf(ItemGroup::Staffs));
    };
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsCrossbowOrLaterCode, closed), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsCrossbowOrLaterCode, halfOpen), 0);
    EXPECT_TRUE(IsCrossbowOrLaterCode(ItemCode{0x811}));
    EXPECT_FALSE(IsCrossbowOrLaterCode(ItemCode{0x80f}));
}

// As models (Skills/HeroSkillsElf.cpp): 0xa1a..0xa20 and 0xa22..0xc11.
TEST(ItemCodeTest, TheCrossbowsAndTheLaterBowsOfTheOlderChecksAsModels)
{
    const auto closed = [](ModelSlot value)
    {
        return (value >= ItemModels::Crossbow && value <= ItemModels::AquaGoldCrossbow) ||
               (value >= ItemModels::SaintCrossbow && value <= Offset(FirstModelOf(ItemGroup::Staffs), -1));
    };
    EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(&IsCrossbowOrLaterModel, closed), 0);
}

// The Divine weapons of Archangel, as Kernel/ItemState.cpp, Npc/NpcWindowSteps.cpp, Items/HudItems.cpp and the
// tooltips list them.
TEST(ItemCodeTest, TheFourDivineWeaponsOfArchangel)
{
    const auto listed = [](ItemCode value)
    {
        return value == ItemCodes::DivineSwordOfArchangel || value == ItemCodes::DivineCrossbowOfArchangel ||
               value == ItemCodes::DivineStaffOfArchangel || value == ItemCodes::DivineScepterOfArchangel;
    };
    EXPECT_EQ(DifferencesOverEveryWord<ItemCode>(&IsArchangelWeaponCode, listed), 0);
    EXPECT_EQ(DifferencesOverEveryWord<ModelSlot>(&IsArchangelWeaponModel, [&listed](ModelSlot value)
                                                  { return listed(ItemCodeOfModel(value)); }),
              0);
    EXPECT_TRUE(IsArchangelWeaponCode(ItemCode{0x13}));
    EXPECT_TRUE(IsArchangelWeaponModel(ModelSlot{0x225}));
    EXPECT_FALSE(IsArchangelWeaponCode(ItemCode{0x225}));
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
