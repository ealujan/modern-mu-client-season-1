#include "Kernel/ItemState.h"

#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"

#include "support/SystemCrashReports.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <span>

namespace
{
using Client::Kernel::InitializeItemState;
using Client::Kernel::ItemState;
using Client::Kernel::LevelOf;
using Client::Tables::FirstCodeOf;
using Client::Tables::ItemCodeOf;
using Client::Tables::ItemGroup;
using Client::Tables::ItemRecord;
using Client::Tables::LastCodeOf;
using Metadata = std::array<std::byte, Client::Tables::ItemRecordSize>;
namespace Codes = Client::Tables::ItemCodes;
namespace Layout = Client::Tables::ItemRecordLayout;

constexpr std::uint16_t Id(Client::Tables::ItemCode code)
{
    return Client::Tables::Word(code);
}

void Initialize(ItemState& item, const Metadata& metadata, std::uint32_t b1 = 0, std::uint32_t b3 = 0,
                std::uint32_t b4 = 0)
{
    const std::uint16_t contextWord = 1000;
    InitializeItemState(item, ItemRecord(metadata), {b1, b3, b4}, contextWord, {});
}

// Catches an undue full initialization, erased previous values and missed stores.
TEST(ItemStateTest, CopiesMetadataAndPreservesUntouchedFields)
{
    ItemState item;
    item.id = Id(ItemCodeOf(ItemGroup::Swords, 32));
    item.durability = 77;
    item.flags1b = 88;
    item.flags1c = 99;
    item.occupied = 0x12345678;
    item.gridColumn = 13;
    item.gridRow = 27;
    item.optionBytes.fill(0xa5);
    Metadata metadata{};
    metadata[Layout::TwoHanded] = std::byte{9};
    metadata[Layout::AttackSpeed] = std::byte{10};
    metadata[Layout::DamageMin] = std::byte{11};
    metadata[Layout::DamageMax] = std::byte{12};
    metadata[Layout::DefenseRate] = std::byte{13};
    metadata[Layout::Defense] = std::byte{14};
    metadata[Layout::MagicDefense] = std::byte{15};
    metadata[Layout::WalkSpeed] = std::byte{16};
    metadata[Layout::MagicPower] = std::byte{17};
    Initialize(item, metadata);
    EXPECT_EQ(item.scalar1Low, 0u);
    EXPECT_EQ(item.twoHanded, 9);
    EXPECT_EQ(item.attackSpeed, 10);
    EXPECT_EQ(item.damageMin, 11);
    EXPECT_EQ(item.damageMax, 12);
    EXPECT_EQ(item.defenseRate, 13);
    EXPECT_EQ(item.defense, 14);
    EXPECT_EQ(item.magicDefense, 15);
    EXPECT_EQ(item.walkSpeed, 16);
    EXPECT_EQ(item.magicPower, 8);
    EXPECT_EQ(item.requiredStrength, 0);
    EXPECT_EQ(item.requiredAgility, 0);
    EXPECT_EQ(item.requiredEnergy, 0);
    EXPECT_EQ(item.requiredVitality, 0);
    EXPECT_EQ(item.requiredLeadership, 0);
    EXPECT_EQ(item.requiredLevel, 0);
    EXPECT_EQ(item.optionCount, 0);
    EXPECT_EQ(item.optionBytes[0], 0xa5);
    EXPECT_EQ(item.OptionValue(0), 0xa5);
    EXPECT_EQ(item.durability, 77);
    EXPECT_EQ(item.flags1b, 88);
    EXPECT_EQ(item.flags1c, 99);
    EXPECT_EQ(item.occupied, 0x12345678u);
    EXPECT_EQ(item.gridColumn, 13);
    EXPECT_EQ(item.gridRow, 27);
}

// Fourteen and fifteen use the table's default; the bonus does not saturate at thirteen.
TEST(ItemStateTest, CoversAllLevelThresholdsWithIndependentLiterals)
{
    constexpr std::array<std::uint16_t, 16> Expected{1, 4, 7, 10, 13, 16, 19, 22, 25, 28, 32, 37, 43, 50, 28, 28};
    Metadata metadata{};
    metadata[Layout::DamageMin] = std::byte{1};
    for (std::uint32_t level = 0; level < Expected.size(); ++level)
    {
        SCOPED_TRACE(level);
        ItemState item;
        Initialize(item, metadata, level << 3);
        EXPECT_EQ(item.damageMin, Expected[level]);
    }
}

TEST(ItemStateTest, RetainsFullThirdScalarForTheOrbOfSummoningOverride)
{
    Metadata metadata{};
    constexpr std::array<std::uint16_t, 16> Expected{30,     60,     90,     130,    170,    210,    300,    0xabcd,
                                                     0xabcd, 0xabcd, 0xabcd, 0xabcd, 0xabcd, 0xabcd, 0xabcd, 0xabcd};
    for (std::uint32_t level = 0; level < Expected.size(); ++level)
    {
        SCOPED_TRACE(level);
        ItemState item;
        item.id = Id(Codes::OrbOfSummoning);
        Initialize(item, metadata, 0xdead0000 | (level << 3), 0x1234abcd, 0xaabb0000);
        EXPECT_EQ(item.requiredEnergy, Expected[level]);
    }
}

TEST(ItemStateTest, NinthTagOverwritesTheFirstValueAndKeepsTagOnlyValues)
{
    Metadata metadata{};
    metadata[Layout::Skill] = std::byte{0x70};
    ItemState item;
    item.id = Id(ItemCodeOf(ItemGroup::Swords, 1));
    item.optionBytes.fill(0xa5);
    Initialize(item, metadata, 0x85, 0x3f);
    constexpr std::array<std::uint8_t, 9> Tags{0x70, 0x54, 0x50, 0x5c, 0x5d, 0x5e, 0x61, 0x62, 0x63};
    ASSERT_EQ(item.optionCount, 9);
    for (std::uint8_t index = 0; index < Tags.size(); ++index)
    {
        EXPECT_EQ(item.OptionTag(index), Tags[index]);
    }
    EXPECT_EQ(item.OptionValue(0), 0x63);
    EXPECT_EQ(item.OptionValue(1), 0xa5);
    EXPECT_EQ(item.OptionValue(2), 4);
    EXPECT_EQ(item.OptionValue(3), 0xa5);
    EXPECT_EQ(item.OptionValue(4), 50);
    EXPECT_EQ(item.OptionValue(5), 2);
    EXPECT_EQ(item.OptionValue(6), 7);
    EXPECT_EQ(item.OptionValue(7), 0xa5);
    EXPECT_EQ(item.OptionValue(8), 0xa5);
    EXPECT_EQ(item.requiredStrength, 5);
}

TEST(ItemStateTest, NinthArmorTagOverwritesValueZeroWithoutClearingTheOtherTagOnlyValues)
{
    Metadata metadata{};
    metadata[Layout::Skill] = std::byte{0x70};
    ItemState item;
    item.id = Id(FirstCodeOf(ItemGroup::Shields));
    item.optionBytes.fill(0xa5);
    Initialize(item, metadata, 0x85, 0x3f);
    constexpr std::array<std::uint8_t, 9> Tags{0x70, 0x54, 0x52, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b};
    constexpr std::array<std::uint8_t, 9> Values{0x5b, 0xa5, 5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa5};
    ASSERT_EQ(item.optionCount, 9);
    for (std::uint8_t index = 0; index < Tags.size(); ++index)
    {
        SCOPED_TRACE(index);
        EXPECT_EQ(item.OptionTag(index), Tags[index]);
        EXPECT_EQ(item.OptionValue(index), Values[index]);
    }
    EXPECT_EQ(item.requiredStrength, 5);
}

TEST(ItemStateTest, AppliesSpecialOptionFamiliesInOrder)
{
    Metadata metadata{};
    ItemState item;
    item.id = Id(Codes::WingsOfSpirit);
    Initialize(item, metadata, 0x0b, 0x7f);
    constexpr std::array<std::uint8_t, 6> Tags{0x64, 0x65, 0x66, 0x67, 0x61, 0x55};
    constexpr std::array<std::uint8_t, 6> Values{55, 55, 3, 50, 5, 7};
    ASSERT_EQ(item.optionCount, 6);
    for (std::uint8_t index = 0; index < Tags.size(); ++index)
    {
        EXPECT_EQ(item.OptionTag(index), Tags[index]);
        EXPECT_EQ(item.OptionValue(index), Values[index]);
    }
    item.id = Id(Codes::CapeOfLord);
    Initialize(item, metadata, 0x0b, 0x3f);
    constexpr std::array<std::uint8_t, 7> OtherTags{0x96, 0x94, 0x64, 0x65, 0x66, 0x90, 0x50};
    constexpr std::array<std::uint8_t, 7> OtherValues{17, 22, 55, 55, 3, 15, 12};
    ASSERT_EQ(item.optionCount, 7);
    for (std::uint8_t index = 0; index < OtherTags.size(); ++index)
    {
        EXPECT_EQ(item.OptionTag(index), OtherTags[index]);
        EXPECT_EQ(item.OptionValue(index), OtherValues[index]);
    }
}

TEST(ItemStateTest, ClassifiesSignedIdsWithPriorityAndLevelExceptions)
{
    struct Case
    {
        std::uint16_t id;
        std::uint8_t level;
        std::uint8_t expected;
    };
    constexpr std::array Cases{Case{0, 0, 0},
                               Case{Id(Codes::ShortBow), 0, 1},
                               Case{Id(Codes::Bolt), 0, 1},
                               Case{Id(ItemCodeOf(ItemGroup::Bows, 8)), 0, 0},
                               Case{Id(Codes::CelestialBow), 0, 1},
                               Case{Id(FirstCodeOf(ItemGroup::Shields)), 0, 1},
                               Case{Id(FirstCodeOf(ItemGroup::Helms)), 0, 2},
                               Case{Id(FirstCodeOf(ItemGroup::Armors)), 0, 3},
                               Case{Id(FirstCodeOf(ItemGroup::Pants)), 0, 4},
                               Case{Id(FirstCodeOf(ItemGroup::Gloves)), 0, 5},
                               Case{Id(FirstCodeOf(ItemGroup::Boots)), 0, 6},
                               Case{Id(Codes::WingsOfElf), 0, 7},
                               Case{Id(Codes::OrbOfTwistingSlash), 0, 0xff},
                               Case{Id(Codes::DarkRaven), 0, 1},
                               Case{Id(FirstCodeOf(ItemGroup::Helpers)), 0, 8},
                               Case{Id(Codes::RingOfIce), 0, 10},
                               Case{Id(Codes::WizardsRing), 0, 10},
                               Case{Id(Codes::WizardsRing), 3, 10},
                               Case{Id(Codes::WizardsRing), 4, 9},
                               Case{Id(Codes::RingOfMagic), 0, 10},
                               Case{Id(Codes::PendantOfIce), 0, 9},
                               Case{Id(LastCodeOf(ItemGroup::Helpers)), 0, 9},
                               Case{Id(FirstCodeOf(ItemGroup::Potions)), 0, 0xff},
                               Case{0xffff, 0, 0xff},
                               Case{Id(LastCodeOf(ItemGroup::Spears)), 0, 0},
                               Case{Id(ItemCodeOf(ItemGroup::Bows, 16)), 0, 0},
                               Case{Id(Codes::DivineCrossbowOfArchangel), 0, 0},
                               Case{Id(LastCodeOf(ItemGroup::Staffs)), 0, 0},
                               Case{Id(LastCodeOf(ItemGroup::Shields)), 0, 1},
                               Case{Id(LastCodeOf(ItemGroup::Helms)), 0, 2},
                               Case{Id(LastCodeOf(ItemGroup::Armors)), 0, 3},
                               Case{Id(LastCodeOf(ItemGroup::Pants)), 0, 4},
                               Case{Id(LastCodeOf(ItemGroup::Gloves)), 0, 5},
                               Case{Id(LastCodeOf(ItemGroup::Boots)), 0, 6},
                               Case{Id(Codes::WingsOfDarkness), 0, 7},
                               Case{Id(LastCodeOf(ItemGroup::Wings)), 0, 0xff},
                               Case{Id(Codes::ContractSummon), 0, 8},
                               Case{Id(Codes::OrderGuardianLifeStone), 0, 10},
                               Case{Id(Codes::PendantOfLightning), 0, 9},
                               Case{Id(Codes::AbsoluteWeaponOfArchangel), 0, 9},
                               Case{Id(Codes::RingOfFire), 0, 10},
                               Case{Id(Codes::PendantOfAbility), 0, 9},
                               Case{0x8000, 0, 0xff}};
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        Initialize(item, Metadata{}, static_cast<std::uint32_t>(entry.level) << 3);
        EXPECT_EQ(item.part, entry.expected);
    }
}
// Catches missing P/Q bonuses, T27 used instead of T26 and requirements before the right scale.
TEST(ItemStateTest, CalculatesAllMetadataFieldsAndSeparateArmorFormula)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{100};
    metadata[Layout::DamageMin] = std::byte{20};
    metadata[Layout::DamageMax] = std::byte{30};
    metadata[Layout::DefenseRate] = std::byte{50};
    metadata[Layout::Defense] = std::byte{60};
    metadata[Layout::MagicDefense] = std::byte{70};
    metadata[Layout::MagicPower] = std::byte{40};
    for (const std::size_t offset :
         std::array<std::size_t, 6>{Layout::RequiredStrength, Layout::RequiredAgility, Layout::RequiredEnergy,
                                    Layout::RequiredVitality, Layout::RequiredLeadership, Layout::RequiredLevel})
    {
        metadata[offset] = std::byte{100};
    }
    ItemState item;
    item.id = 1;
    Initialize(item, metadata, 10 << 3, 1, 1);
    EXPECT_EQ(item.damageMin, 69);
    EXPECT_EQ(item.damageMax, 79);
    EXPECT_EQ(item.defenseRate, 98);
    EXPECT_EQ(item.magicPower, 65);
    EXPECT_EQ(item.defense, 130);
    EXPECT_EQ(item.magicDefense, 101);
    EXPECT_EQ(item.requiredStrength, 485);
    EXPECT_EQ(item.requiredAgility, 485);
    EXPECT_EQ(item.requiredEnergy, 640);
    EXPECT_EQ(item.requiredVitality, 485);
    EXPECT_EQ(item.requiredLeadership, 100);
    EXPECT_EQ(item.requiredLevel, 120);
    item.id = Id(FirstCodeOf(ItemGroup::Shields));
    Initialize(item, metadata, 10 << 3, 1, 1);
    EXPECT_EQ(item.defense, 82);
    item.id = Id(Codes::ChaosDragonAxe);
    Initialize(item, metadata, 10 << 3, 1, 1);
    EXPECT_EQ(item.damageMin, 74);
    item.id = Id(Codes::ChaosNatureBow);
    Initialize(item, metadata, 10 << 3, 1, 1);
    EXPECT_EQ(item.damageMin, 89);
    item.id = Id(Codes::ChaosLightningStaff);
    Initialize(item, metadata, 10 << 3, 1, 1);
    EXPECT_EQ(item.damageMin, 84);
}

// Expected values from the ASM contract of 0x54bf40 c338..c433: 2*min(L,9)+h for these families.
TEST(ItemStateTest, UsesTheTwofoldDefenseLevelAdjustmentOnlyForTheSpecialFamilies)
{
    Metadata metadata{};
    metadata[Layout::Defense] = std::byte{60};
    struct Case
    {
        std::uint16_t id;
        std::uint16_t expected;
    };
    constexpr std::array Cases{Case{Id(Codes::WingsOfSatan), 91},    Case{Id(Codes::WingsOfSpirit), 82},
                               Case{Id(Codes::WingsOfSoul), 82},     Case{Id(Codes::WingsOfDragon), 82},
                               Case{Id(Codes::WingsOfDarkness), 82}, Case{Id(Codes::OrbOfTwistingSlash), 91},
                               Case{Id(Codes::CapeOfLord), 82},      Case{Id(ItemCodeOf(ItemGroup::Helpers, 31)), 91}};
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        Initialize(item, metadata, 10 << 3);
        EXPECT_EQ(item.defense, entry.expected);
    }
}

TEST(ItemStateTest, LowTwoB4BitsOfThreeNeitherEnablePNorRestoreSuppressedQ)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{100};
    metadata[Layout::DamageMin] = std::byte{20};
    metadata[Layout::Defense] = std::byte{60};
    metadata[Layout::RequiredStrength] = std::byte{100};
    ItemState item;
    item.id = Id(Codes::WingsOfSpirit);
    Initialize(item, metadata, 0, 1, 0xffff0003);
    EXPECT_EQ(item.damageMin, 20);
    EXPECT_EQ(item.defense, 60);
    EXPECT_EQ(item.requiredStrength, 320);
    item.id = 1;
    Initialize(item, metadata, 0, 1, 0xffff0003);
    EXPECT_EQ(item.damageMin, 30);
    EXPECT_EQ(item.defense, 91);
    EXPECT_EQ(item.requiredStrength, 395);
}

TEST(ItemStateTest, WrapsTheDefenseRateWithAndWithoutTheQBonus)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{1};
    metadata[Layout::DefenseRate] = std::byte{255};
    ItemState item;
    Initialize(item, metadata, 13 << 3);
    EXPECT_EQ(item.defenseRate, 48);
    Initialize(item, metadata, 13 << 3, 1);
    // 255 + (25*255/1+5) +27+22 = 6684, whose low8 is 28.
    EXPECT_EQ(item.defenseRate, 28);
}

TEST(ItemStateTest, AppliesTheSpecialBonusToDamageMaxAndMagicPowerOnlyWithANonzeroDenominator)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{100};
    metadata[Layout::DamageMin] = std::byte{20};
    metadata[Layout::DamageMax] = std::byte{30};
    metadata[Layout::MagicPower] = std::byte{40};
    ItemState item;
    item.id = Id(Codes::ChaosNatureBow);
    Initialize(item, metadata, 10 << 3, 1, 1);
    // k=30 tells both fields apart from the ordinary formula (79/65).
    EXPECT_EQ(item.damageMax, 99);
    EXPECT_EQ(item.magicPower, 72);
    metadata[Layout::Level] = std::byte{0};
    Initialize(item, metadata, 10 << 3, 1, 1);
    EXPECT_EQ(item.damageMax, 66);
    EXPECT_EQ(item.magicPower, 56);
}

TEST(ItemStateTest, KeepsTheDenominatorAndItsPlusThirtyWiderThanAWord)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{0xff};
    metadata[Layout::Level + 1] = std::byte{0xff};
    metadata[Layout::DamageMin] = std::byte{1};
    metadata[Layout::Defense] = std::byte{1};
    metadata[Layout::MagicPower] = std::byte{1};
    metadata[Layout::RequiredStrength] = std::byte{100};
    ItemState item;
    Initialize(item, metadata, 0, 0, 1);
    EXPECT_EQ(item.damageMin, 1650);
    EXPECT_EQ(item.defense, 15299);
    EXPECT_EQ(item.magicPower, 38);
    EXPECT_EQ(item.requiredStrength, 92);
}

TEST(ItemStateTest, WrapsByteBeforeItsLogicalShift)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{1};
    metadata[Layout::MagicPower] = std::byte{255};
    ItemState item;
    Initialize(item, metadata, 13 << 3, 1);
    EXPECT_EQ(item.magicPower, 40);
    item.id = Id(Codes::BattleScepter);
    Initialize(item, metadata, 13 << 3, 1);
    EXPECT_EQ(item.magicPower, 14);
}

TEST(ItemStateTest, WrapsProductsTo32BitsBeforeSignedDivisionTruncatingTowardZero)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{0x40};
    metadata[Layout::Level + 1] = std::byte{0x9c}; // e=40000
    for (const std::size_t offset :
         std::array<std::size_t, 5>{Layout::RequiredStrength, Layout::RequiredAgility, Layout::RequiredEnergy,
                                    Layout::RequiredVitality, Layout::RequiredLeadership})
    {
        metadata[offset] = std::byte{0xff};
        metadata[offset + 1] = std::byte{0xff};
    }
    ItemState item;
    Initialize(item, metadata, 15 << 3, 1);
    // low32(40070*65535*3)=3582995054 => -711972242 /100=-7119722.
    EXPECT_EQ(item.requiredStrength, 23722);
    EXPECT_EQ(item.requiredAgility, 23722);
    EXPECT_EQ(item.requiredEnergy, 3660);
    EXPECT_EQ(item.requiredVitality, 23722);
    EXPECT_EQ(item.requiredLeadership, 65535); // raw overwrite after the requirement
    item.id = Id(Codes::ScrollOfTheEmperor);
    Initialize(item, metadata, 15 << 3, 1);
    EXPECT_EQ(item.requiredLeadership, 170);
}

TEST(ItemStateTest, PreservesOverridePriorityAndTheBonusExclusions)
{
    Metadata metadata{};
    metadata[Layout::RequiredLevel] = std::byte{100};
    struct Case
    {
        std::uint16_t id;
        std::uint16_t expected;
    };
    constexpr std::array Cases{Case{Id(Codes::WingsOfSpirit), 110},
                               Case{Id(Codes::OrbOfTwistingSlash), 120},
                               Case{Id(FirstCodeOf(ItemGroup::Helpers)), 120},
                               Case{Id(Codes::HornOfDoom), 100},
                               Case{Id(ItemCodeOf(ItemGroup::Helpers, 1)), 128},
                               Case{Id(Codes::BoneBlade), 100},
                               Case{Id(Codes::SylphWindBow), 100},
                               Case{Id(Codes::DragonKnightHelm), 100},
                               Case{Id(Codes::SunlightArmor), 100},
                               Case{Id(ItemCodeOf(ItemGroup::Boots, 34)), 120},
                               Case{Id(ItemCodeOf(ItemGroup::Helms, 28)), 120},
                               Case{Id(Codes::SunlightHelm), 100},
                               Case{Id(ItemCodeOf(ItemGroup::Helms, 34)), 120},
                               Case{Id(ItemCodeOf(ItemGroup::Armors, 28)), 120},
                               Case{Id(Codes::DragonKnightArmor), 100},
                               Case{Id(ItemCodeOf(ItemGroup::Armors, 34)), 120},
                               Case{Id(ItemCodeOf(ItemGroup::Pants, 28)), 120},
                               Case{Id(Codes::DragonKnightPants), 100},
                               Case{Id(Codes::SunlightPants), 100},
                               Case{Id(ItemCodeOf(ItemGroup::Pants, 34)), 120},
                               Case{Id(ItemCodeOf(ItemGroup::Gloves, 28)), 120},
                               Case{Id(Codes::DragonKnightGloves), 100},
                               Case{Id(Codes::SunlightGloves), 100},
                               Case{Id(ItemCodeOf(ItemGroup::Gloves, 34)), 120},
                               Case{Id(ItemCodeOf(ItemGroup::Boots, 28)), 120},
                               Case{Id(Codes::DragonKnightBoots), 100},
                               Case{Id(Codes::SunlightBoots), 100},
                               Case{0xffff, 0},
                               Case{0x8000, 0}};
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        Initialize(item, metadata, 2 << 3, 1);
        EXPECT_EQ(item.requiredLevel, entry.expected);
    }
}

TEST(ItemStateTest, SuppressesQForExceptionalIdsButRestoresItWithLowTwoBitsOfB4)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{100};
    metadata[Layout::DamageMin] = std::byte{20};
    for (const std::uint16_t id : std::array<std::uint16_t, 9>{
             Id(Codes::WingsOfSpirit), Id(Codes::WingsOfSoul), Id(Codes::WingsOfDragon), Id(Codes::WingsOfDarkness),
             Id(Codes::DivineSwordOfArchangel), Id(Codes::DivineCrossbowOfArchangel), Id(Codes::DivineStaffOfArchangel),
             Id(Codes::DivineScepterOfArchangel), Id(Codes::CapeOfLord)})
    {
        SCOPED_TRACE(id);
        ItemState item;
        item.id = id;
        Initialize(item, metadata, 0, 1);
        EXPECT_EQ(item.damageMin, 20);
        Initialize(item, metadata, 0xdead0000, 0xabcd0001, 0xbeef0005);
        EXPECT_EQ(item.damageMin, 38);
        EXPECT_EQ(item.scalar1Low, 0u);
    }
}

TEST(ItemStateTest, RoutesTheOptionMagnitudeAcrossEveryIdFamily)
{
    struct Case
    {
        std::uint16_t id;
        std::uint8_t tag;
        std::uint8_t value;
        std::uint16_t requirement;
    };
    constexpr std::array Cases{Case{1, 0x50, 28, 35},
                               Case{Id(FirstCodeOf(ItemGroup::Staffs)), 0x51, 28, 35},
                               Case{Id(FirstCodeOf(ItemGroup::Shields)), 0x52, 35, 35},
                               Case{Id(FirstCodeOf(ItemGroup::Helms)), 0x53, 28, 35},
                               Case{Id(Codes::RingOfIce), 0x55, 7, 0},
                               Case{Id(Codes::RingOfMagic), 0xb0, 7, 0},
                               Case{Id(Codes::PendantOfAbility), 0xb1, 7, 0},
                               Case{Id(Codes::WingsOfElf), 0x55, 7, 0},
                               Case{Id(Codes::WingsOfHeaven), 0x51, 28, 0},
                               Case{Id(Codes::WingsOfSatan), 0x50, 28, 0},
                               Case{Id(Codes::WingsOfSpirit), 0x50, 28, 0},
                               Case{Id(Codes::WingsOfSoul), 0x55, 7, 0},
                               Case{Id(Codes::WingsOfDragon), 0x55, 7, 0},
                               Case{Id(Codes::WingsOfDarkness), 0x51, 28, 0}};
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        Initialize(item, Metadata{}, 3, 0x40);
        ASSERT_EQ(item.optionCount, 1);
        EXPECT_EQ(item.OptionTag(0), entry.tag);
        EXPECT_EQ(item.OptionValue(0), entry.value);
        EXPECT_EQ(item.requiredStrength, entry.requirement);
    }
}

TEST(ItemStateTest, AddsTheThreeHornOfDinorantOptionsAndTheLateWizardsRingOptions)
{
    ItemState item;
    item.id = Id(Codes::HornOfDinorant);
    Initialize(item, Metadata{}, 3, 0x40);
    ASSERT_EQ(item.optionCount, 3);
    EXPECT_EQ(item.OptionTag(0), 0x68);
    EXPECT_EQ(item.OptionTag(1), 0x67);
    EXPECT_EQ(item.OptionTag(2), 0x61);
    EXPECT_EQ(item.OptionValue(0), 5);
    EXPECT_EQ(item.OptionValue(1), 50);
    EXPECT_EQ(item.OptionValue(2), 5);
    EXPECT_EQ(item.requiredStrength, 0);
    item.id = Id(Codes::WizardsRing);
    Initialize(item, Metadata{}, 3 << 3);
    ASSERT_EQ(item.optionCount, 3);
    EXPECT_EQ(item.OptionTag(0), 0x60);
    EXPECT_EQ(item.OptionTag(1), 0x5e);
    EXPECT_EQ(item.OptionTag(2), 0x61);
    EXPECT_EQ(item.OptionValue(2), 10);
    Initialize(item, Metadata{}, 4 << 3);
    EXPECT_EQ(item.optionCount, 0);
}

TEST(ItemStateTest, KeepsValuesForAllSixArmorTags)
{
    ItemState item;
    item.id = Id(FirstCodeOf(ItemGroup::Shields));
    item.optionBytes.fill(0x79);
    Initialize(item, Metadata{}, 0, 0x3f);
    ASSERT_EQ(item.optionCount, 6);
    constexpr std::array<std::uint8_t, 6> Tags{0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b};
    for (std::uint8_t index = 0; index < Tags.size(); ++index)
    {
        EXPECT_EQ(item.OptionTag(index), Tags[index]);
        EXPECT_EQ(item.OptionValue(index), 0x79);
    }
}

TEST(ItemStateTest, HandlesZeroDenominatorAndForcesPFromEitherSpecialB4Value)
{
    Metadata metadata{};
    metadata[Layout::DamageMin] = std::byte{255};
    metadata[Layout::Defense] = std::byte{255};
    metadata[Layout::MagicPower] = std::byte{250};
    for (const std::uint32_t b4 : {1u, 2u})
    {
        ItemState item;
        Initialize(item, metadata, 10 << 3, 0, b4);
        EXPECT_EQ(item.damageMin, 291);
        EXPECT_EQ(item.defense, 314);
        EXPECT_EQ(item.magicPower, 33);
    }
}

TEST(ItemStateTest, ExcludesBoltAndArrowFromTag54AndMagnitude)
{
    Metadata metadata{};
    for (const std::uint16_t id : std::array<std::uint16_t, 2>{Id(Codes::Bolt), Id(Codes::Arrow)})
    {
        ItemState item;
        item.id = id;
        item.optionCount = 2;
        item.requiredStrength = 99;
        Initialize(item, metadata, 7, 0x40);
        EXPECT_EQ(item.optionCount, 0);
        EXPECT_EQ(item.requiredStrength, 0);
    }
}

TEST(ItemStateTest, SelectsBothLateTagFamiliesAndKeepsTheLiteralSeven)
{
    Metadata metadata{};
    struct Case
    {
        std::uint16_t id;
        std::uint8_t tag4;
        std::uint8_t tag3;
    };
    constexpr std::array Cases{Case{1, 0x5d, 0x5e},
                               Case{Id(Codes::Bolt), 0x5d, 0x5e},
                               Case{Id(Codes::Arrow), 0x5d, 0x5e},
                               Case{Id(FirstCodeOf(ItemGroup::Staffs)), 0x5f, 0x60},
                               Case{Id(Codes::PendantOfLightning), 0x5f, 0x60},
                               Case{Id(Codes::PendantOfFire), 0x5d, 0x5e},
                               Case{Id(Codes::PendantOfIce), 0x5f, 0x60},
                               Case{Id(ItemCodeOf(ItemGroup::Helpers, 26)), 0x5d, 0x5e},
                               Case{Id(Codes::PendantOfWater), 0x5f, 0x60},
                               Case{Id(Codes::PendantOfAbility), 0x5d, 0x5e}};
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        item.optionBytes.fill(0x7a);
        Initialize(item, metadata, 0, 0x3f);
        ASSERT_EQ(item.optionCount, 6);
        EXPECT_EQ(item.OptionTag(0), 0x5c);
        EXPECT_EQ(item.OptionTag(1), entry.tag4);
        EXPECT_EQ(item.OptionTag(2), entry.tag3);
        EXPECT_EQ(item.OptionTag(3), 0x61);
        EXPECT_EQ(item.OptionTag(4), 0x62);
        EXPECT_EQ(item.OptionTag(5), 0x63);
        EXPECT_EQ(item.OptionValue(0), 0x7a);
        EXPECT_EQ(item.OptionValue(1), 50);
        EXPECT_EQ(item.OptionValue(2), 2);
        EXPECT_EQ(item.OptionValue(3), 7);
        EXPECT_EQ(item.OptionValue(4), 0x7a);
        EXPECT_EQ(item.OptionValue(5), 0x7a);
    }
}

// The double stands for the required boundary; it does not credit its transitive helpers.
TEST(ItemStateTest, Calls4225d0OnTheSameDestinationBeforeClassification)
{
    Metadata metadata{};
    metadata[Layout::Skill] = std::byte{0x70};
    ItemState item;
    item.id = Id(Codes::DarkHorse);
    item.part = 0xa5;
    item.optionBytes.fill(0x79);
    const std::uint16_t contextWord = 0;
    unsigned calls = 0;
    InitializeItemState(item, ItemRecord(metadata), {0x87, 0x3f, 0}, contextWord,
                        [&](ItemState& destination)
                        {
                            ++calls;
                            EXPECT_EQ(&destination, &item);
                            EXPECT_EQ(destination.scalar1Low, 0x87u);
                            EXPECT_EQ(destination.part, 0xa5);
                            EXPECT_EQ(destination.optionCount, 1);
                            EXPECT_EQ(destination.OptionTag(0), 0x70);
                            EXPECT_EQ(destination.requiredStrength, 0);
                            destination.optionBytes[9] = 42;
                            destination.optionBytes[1] = 0x96;
                            destination.optionCount = 2;
                        });
    EXPECT_EQ(calls, 1u);
    ASSERT_EQ(item.optionCount, 2);
    EXPECT_EQ(item.OptionTag(1), 0x96);
    EXPECT_EQ(item.OptionValue(1), 42);
    EXPECT_EQ(item.part, 8);
    item.id = 1;
    InitializeItemState(item, ItemRecord(metadata), {}, contextWord, [&](ItemState&) { ++calls; });
    EXPECT_EQ(calls, 1u);
}

TEST(ItemStateTest, AnAbsentRequired4225d0CannotSilentlySucceed)
{
    ItemState item;
    item.id = Id(Codes::DarkHorse);
    const Metadata metadata{};
    const std::uint16_t contextWord = 0;
    EXPECT_THROW(InitializeItemState(item, ItemRecord(metadata), {}, contextWord, {}), std::bad_function_call);
}

TEST(ItemStateTest, PreservesNinthTagAliasingInTheCapeOfLordFamily)
{
    Metadata metadata{};
    metadata[Layout::Skill] = std::byte{0x70};
    ItemState item;
    item.id = Id(Codes::CapeOfLord);
    item.optionBytes.fill(0x79);
    Initialize(item, metadata, 0x87, 0x7f);
    ASSERT_EQ(item.optionCount, 9);
    EXPECT_EQ(item.OptionTag(0), 0x96);
    EXPECT_EQ(item.OptionTag(6), 0x70);
    EXPECT_EQ(item.OptionTag(7), 0x54);
    EXPECT_EQ(item.OptionTag(8), 0x50);
    EXPECT_EQ(item.OptionValue(0), 0x50);
    EXPECT_EQ(item.OptionValue(8), 28);
}

TEST(ItemStateTest, SwitchesTheMagnitudeFamilyOnBit5)
{
    struct Case
    {
        std::uint16_t id;
        std::uint8_t tag;
        std::uint8_t value;
    };
    constexpr std::array Cases{Case{Id(Codes::WingsOfSpirit), 0x55, 7}, Case{Id(Codes::WingsOfSoul), 0x51, 28},
                               Case{Id(Codes::WingsOfDragon), 0x50, 28}, Case{Id(Codes::WingsOfDarkness), 0x50, 28}};
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        Initialize(item, Metadata{}, 3, 0x60);
        ASSERT_EQ(item.optionCount, 1);
        EXPECT_EQ(item.OptionTag(0), entry.tag);
        EXPECT_EQ(item.OptionValue(0), entry.value);
    }
}

TEST(ItemStateTest, AppliesTheTransformationRingLevelOverrideBeforeTheQBonus)
{
    struct Case
    {
        std::uint32_t level;
        std::uint32_t q;
        std::uint16_t expected;
    };
    constexpr std::array Cases{Case{2, 0, 20}, Case{3, 0, 50}, Case{2, 1, 40}, Case{3, 1, 70}};
    for (const auto& entry : Cases)
    {
        ItemState item;
        item.id = Id(Codes::TransformationRing);
        Initialize(item, Metadata{}, entry.level << 3, entry.q);
        EXPECT_EQ(item.requiredLevel, entry.expected);
    }
}

TEST(ItemStateTest, TruncatesTheContextQuotientToAByte)
{
    ItemState item;
    item.id = 1;
    const std::uint16_t contextWord = 65535;
    InitializeItemState(item, ItemRecord(Metadata{}), {0, 0x10, 0}, contextWord, {});
    ASSERT_EQ(item.optionCount, 1);
    EXPECT_EQ(item.OptionTag(0), 0x5d);
    EXPECT_EQ(item.OptionValue(0), 204);
}

// cd8a..cdac/cde5..ce08 read the source's word on reaching the option, after the D+e stores. Both storages are
// valid: a separate word or the source matching D+e.
TEST(ItemStateTest, ReadsTheContextWordLateIncludingWhenItAliasesTheDestinationWord)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{100};
    metadata[Layout::DamageMin] = std::byte{20};
    metadata[Layout::DamageMax] = std::byte{80};
    ItemState separate;
    separate.id = 1;
    const std::uint16_t contextWord = 1000;
    InitializeItemState(separate, ItemRecord(metadata), {0, 0x10, 0}, contextWord, {});
    EXPECT_EQ(contextWord, 1000);
    EXPECT_EQ(separate.damageMax, 90);
    ASSERT_EQ(separate.optionCount, 1);
    EXPECT_EQ(separate.OptionTag(0), 0x5d);
    EXPECT_EQ(separate.OptionValue(0), 50);
    ItemState aliased;
    aliased.id = 1;
    aliased.damageMax = 1000;
    InitializeItemState(aliased, ItemRecord(metadata), {0, 0x10, 0}, aliased.damageMax, {});
    EXPECT_EQ(aliased.damageMax, 90);
    ASSERT_EQ(aliased.optionCount, 1);
    EXPECT_EQ(aliased.OptionTag(0), 0x5d);
    EXPECT_EQ(aliased.OptionValue(0), 4);
}

// Who reads the word: the weapons' late family, signed, and bit 0x10 of B3's low byte. It is what 0x5bc740 must know
// before calling 0x54bf40 with the own record closed (Q-C202).
TEST(ItemStateTest, OnlyTheLateWeaponFamilyWithBit10ReadsTheContextWord)
{
    using Client::Kernel::ReadsTheContextWord;
    for (const std::uint16_t id : std::initializer_list<std::uint16_t>{
             Id(FirstCodeOf(ItemGroup::Swords)), Id(LastCodeOf(ItemGroup::Staffs)), Id(Codes::PendantOfLightning),
             Id(Codes::PendantOfFire), Id(Codes::PendantOfIce), Id(Codes::PendantOfAbility)})
    {
        SCOPED_TRACE(id);
        EXPECT_TRUE(ReadsTheContextWord(id, 0x10));
        EXPECT_TRUE(ReadsTheContextWord(id, 0xffffff10));
        EXPECT_FALSE(ReadsTheContextWord(id, 0xef));
        EXPECT_FALSE(ReadsTheContextWord(id, 0x1000));
    }
    for (const std::uint16_t id :
         std::initializer_list<std::uint16_t>{Id(FirstCodeOf(ItemGroup::Shields)), Id(Codes::OrderGuardianLifeStone),
                                              Id(ItemCodeOf(ItemGroup::Helpers, 14)), Id(Codes::RingOfMagic),
                                              Id(ItemCodeOf(ItemGroup::Helpers, 29)), 0xffff})
    {
        SCOPED_TRACE(id);
        EXPECT_FALSE(ReadsTheContextWord(id, 0x10));
    }
}

// If P forces Q before the requirements, E adds 25 even with B3 initially zero.
TEST(ItemStateTest, PForcesQBeforeRequirementBaseSelection)
{
    Metadata metadata{};
    metadata[Layout::Level] = std::byte{100};
    metadata[Layout::RequiredStrength] = std::byte{100};
    ItemState item;
    Initialize(item, metadata, 0, 0, 1);
    EXPECT_EQ(item.requiredStrength, 395);
}

TEST(ItemStateDeathTest, InvalidTagIndicesStopWithADiagnosticInEveryBuild)
{
    const ItemState item;
    for (const std::uint8_t index : std::array<std::uint8_t, 2>{9, 255})
    {
        EXPECT_DEATH(
            {
                ASSERT_TRUE(Client::Tests::SuppressSystemCrashReports());
                static_cast<void>(item.OptionTag(index));
            },
            "ItemState.*fuera de rango");
    }
}

TEST(ItemStateDeathTest, InvalidValueIndicesStopWithADiagnosticInEveryBuild)
{
    const ItemState item;
    for (const std::uint8_t index : std::array<std::uint8_t, 2>{9, 255})
    {
        EXPECT_DEATH(
            {
                ASSERT_TRUE(Client::Tests::SuppressSystemCrashReports());
                static_cast<void>(item.OptionValue(index));
            },
            "ItemState.*fuera de rango");
    }
}

using GoldenItemState = Client::Tests::GoldenDataTest;

// Real metadata loaded once: expected values from observed records, not from InitializeItemState.
TEST_F(GoldenItemState, UsesTheItemTableOwnedByGameData)
{
    const auto data = Client::Tables::LoadGameData(m_dataRoot);
    ASSERT_TRUE(data.HasValue()) << data.Error();
    ASSERT_TRUE(data.Value().items.has_value());
    struct Case
    {
        std::uint16_t id;
        std::uint16_t field0c;
        std::uint16_t field0e;
        std::uint16_t requirement1e;
        std::uint16_t requirement20;
    };
    constexpr std::array Cases{Case{0, 6, 11, 27, 27}, Case{1, 3, 7, 25, 0},
                               Case{Id(Codes::ChaosDragonAxe), 102, 130, 335, 132},
                               Case{Id(FirstCodeOf(ItemGroup::Shields)), 0, 0, 26, 0}};
    const std::uint16_t contextWord = 0;
    for (const auto& entry : Cases)
    {
        SCOPED_TRACE(entry.id);
        ItemState item;
        item.id = entry.id;
        const auto record = Client::Tables::ItemRecordAt(data.Value().items->table, item.id);
        ASSERT_TRUE(record.has_value());
        InitializeItemState(item, *record, {}, contextWord, {});
        EXPECT_EQ(item.damageMin, entry.field0c);
        EXPECT_EQ(item.damageMax, entry.field0e);
        EXPECT_EQ(item.requiredStrength, entry.requirement1e);
        EXPECT_EQ(item.requiredAgility, entry.requirement20);
    }
}
// The level is bits 3 to 6 of the first scalar, whatever the bits around them and the sign of the value read.
TEST(ItemStateTest, TheLevelIsBitsThreeToSixOfTheFirstScalar)
{
    for (std::uint32_t scalar = 0; scalar < 0x400; ++scalar)
        EXPECT_EQ(LevelOf(scalar), (scalar >> 3) & 0xfu) << scalar;
    EXPECT_EQ(LevelOf(0x07u), 0);
    EXPECT_EQ(LevelOf(0x08u), 1);
    EXPECT_EQ(LevelOf(0x78u), 15);
    EXPECT_EQ(LevelOf(0x80u), 0);
    EXPECT_EQ(LevelOf(-1), 15);
    EXPECT_EQ(LevelOf(std::int16_t{-0x48}), 7);
    ItemState item;
    item.scalar1Low = 0x5d;
    EXPECT_EQ(LevelOf(item), 11);
}
} // namespace
