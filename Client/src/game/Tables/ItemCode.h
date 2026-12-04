#pragma once

#include <array>
#include <cstdint>

// An item's identity: its group and index in Item.bmd, its code (group * 512 + index) and its model, the code plus
// 0x212 (0x60ff50).
namespace Client::Tables
{
enum class ItemGroup : std::uint8_t
{
    Swords,
    Axes,
    Maces,
    Spears,
    Bows,
    Staffs,
    Shields,
    Helms,
    Armors,
    Pants,
    Gloves,
    Boots,
    Wings,
    Helpers,
    Potions,
    Scrolls
};

// 0x60ff50: an item's model is 0x212 plus 512 per group plus its index.
inline constexpr std::uint16_t FirstItemModel = 0x212;
inline constexpr std::uint16_t ItemModelsPerGroup = 512;
[[nodiscard]] constexpr std::uint16_t ItemModel(std::uint8_t group, std::uint16_t index)
{
    return static_cast<std::uint16_t>(FirstItemModel + group * ItemModelsPerGroup + index);
}

inline constexpr std::int16_t ItemCodesEnd = 0x2000;

[[nodiscard]] constexpr std::int16_t ItemCode(ItemGroup group, std::int32_t index) noexcept
{
    return static_cast<std::int16_t>(static_cast<std::int32_t>(group) * ItemModelsPerGroup + index);
}

// The MOVSX of a stored id: an empty slot, 0xffff, reads as -1.
[[nodiscard]] constexpr std::int16_t SignedItemCode(std::uint16_t id) noexcept
{
    return static_cast<std::int16_t>(id);
}

[[nodiscard]] constexpr std::int16_t ModelOf(std::int16_t code) noexcept
{
    return static_cast<std::int16_t>(code + FirstItemModel);
}

// A group ends where the next one starts.
[[nodiscard]] constexpr std::int16_t FirstCodeOf(ItemGroup group) noexcept
{
    return ItemCode(group, 0);
}

[[nodiscard]] constexpr std::int16_t LastCodeOf(ItemGroup group) noexcept
{
    return ItemCode(group, ItemModelsPerGroup - 1);
}

[[nodiscard]] constexpr std::int16_t FirstModelOf(ItemGroup group) noexcept
{
    return ModelOf(FirstCodeOf(group));
}

// Half-open over the group, on a value the caller has already read signed or unsigned.
[[nodiscard]] constexpr bool IsCodeIn(ItemGroup group, std::int32_t code) noexcept
{
    return code >= FirstCodeOf(group) && code < FirstCodeOf(group) + ItemModelsPerGroup;
}

[[nodiscard]] constexpr bool IsModelIn(ItemGroup group, std::int32_t model) noexcept
{
    return IsCodeIn(group, model - FirstItemModel);
}

// The items, by their Item.bmd names.
namespace ItemCodes
{
inline constexpr std::int16_t Katana = ItemCode(ItemGroup::Swords, 3);
inline constexpr std::int16_t SwordOfAssassin = ItemCode(ItemGroup::Swords, 4);
inline constexpr std::int16_t Blade = ItemCode(ItemGroup::Swords, 5);
inline constexpr std::int16_t Gladius = ItemCode(ItemGroup::Swords, 6);
inline constexpr std::int16_t Falchion = ItemCode(ItemGroup::Swords, 7);
inline constexpr std::int16_t SerpentSword = ItemCode(ItemGroup::Swords, 8);
inline constexpr std::int16_t SwordOfSalamander = ItemCode(ItemGroup::Swords, 9);
inline constexpr std::int16_t LightSaber = ItemCode(ItemGroup::Swords, 10);
inline constexpr std::int16_t LegendarySword = ItemCode(ItemGroup::Swords, 11);
inline constexpr std::int16_t HeliacalSword = ItemCode(ItemGroup::Swords, 12);
inline constexpr std::int16_t DoubleBlade = ItemCode(ItemGroup::Swords, 13);
inline constexpr std::int16_t LightningSword = ItemCode(ItemGroup::Swords, 14);
inline constexpr std::int16_t DarkBreaker = ItemCode(ItemGroup::Swords, 17);
inline constexpr std::int16_t ThunderBlade = ItemCode(ItemGroup::Swords, 18);
inline constexpr std::int16_t DivineSwordOfArchangel = ItemCode(ItemGroup::Swords, 19);
inline constexpr std::int16_t KnightBlade = ItemCode(ItemGroup::Swords, 20);
inline constexpr std::int16_t DarkReignBlade = ItemCode(ItemGroup::Swords, 21);
inline constexpr std::int16_t BoneBlade = ItemCode(ItemGroup::Swords, 22);
// Item.bmd spells it "Explotion Blade".
inline constexpr std::int16_t ExplosionBlade = ItemCode(ItemGroup::Swords, 23);
inline constexpr std::int16_t RuneBlade = ItemCode(ItemGroup::Swords, 31);
inline constexpr std::int16_t Tomahawk = ItemCode(ItemGroup::Axes, 3);
inline constexpr std::int16_t BattleAxe = ItemCode(ItemGroup::Axes, 5);
inline constexpr std::int16_t Flaid = ItemCode(ItemGroup::Maces, 2);
inline constexpr std::int16_t CrystalMorningStar = ItemCode(ItemGroup::Maces, 4);
inline constexpr std::int16_t CrystalSword = ItemCode(ItemGroup::Maces, 5);
inline constexpr std::int16_t ChaosDragonAxe = ItemCode(ItemGroup::Maces, 6);
inline constexpr std::int16_t BattleScepter = ItemCode(ItemGroup::Maces, 8);
inline constexpr std::int16_t MasterScepter = ItemCode(ItemGroup::Maces, 9);
inline constexpr std::int16_t GreatScepter = ItemCode(ItemGroup::Maces, 10);
inline constexpr std::int16_t LordScepter = ItemCode(ItemGroup::Maces, 11);
inline constexpr std::int16_t GreatLordScepter = ItemCode(ItemGroup::Maces, 12);
inline constexpr std::int16_t DivineScepterOfArchangel = ItemCode(ItemGroup::Maces, 13);
inline constexpr std::int16_t SoleyScepter = ItemCode(ItemGroup::Maces, 14);
inline constexpr std::int16_t LightSpear = ItemCode(ItemGroup::Spears, 0);
inline constexpr std::int16_t Spear = ItemCode(ItemGroup::Spears, 1);
inline constexpr std::int16_t DragonLance = ItemCode(ItemGroup::Spears, 2);
inline constexpr std::int16_t SerpentSpear = ItemCode(ItemGroup::Spears, 4);
inline constexpr std::int16_t DoublePoleaxe = ItemCode(ItemGroup::Spears, 5);
inline constexpr std::int16_t BillOfBalrog = ItemCode(ItemGroup::Spears, 9);
inline constexpr std::int16_t DragonSpear = ItemCode(ItemGroup::Spears, 10);
inline constexpr std::int16_t ShortBow = ItemCode(ItemGroup::Bows, 0);
inline constexpr std::int16_t ElvenBow = ItemCode(ItemGroup::Bows, 2);
inline constexpr std::int16_t BattleBow = ItemCode(ItemGroup::Bows, 3);
inline constexpr std::int16_t TigerBow = ItemCode(ItemGroup::Bows, 4);
inline constexpr std::int16_t SilverBow = ItemCode(ItemGroup::Bows, 5);
inline constexpr std::int16_t ChaosNatureBow = ItemCode(ItemGroup::Bows, 6);
inline constexpr std::int16_t Bolt = ItemCode(ItemGroup::Bows, 7);
inline constexpr std::int16_t Crossbow = ItemCode(ItemGroup::Bows, 8);
inline constexpr std::int16_t GoldenCrossbow = ItemCode(ItemGroup::Bows, 9);
inline constexpr std::int16_t BlueWingCrossbow = ItemCode(ItemGroup::Bows, 13);
inline constexpr std::int16_t AquaGoldCrossbow = ItemCode(ItemGroup::Bows, 14);
inline constexpr std::int16_t Arrow = ItemCode(ItemGroup::Bows, 15);
inline constexpr std::int16_t SaintCrossbow = ItemCode(ItemGroup::Bows, 16);
inline constexpr std::int16_t CelestialBow = ItemCode(ItemGroup::Bows, 17);
inline constexpr std::int16_t DivineCrossbowOfArchangel = ItemCode(ItemGroup::Bows, 18);
inline constexpr std::int16_t GreatReignCrossbow = ItemCode(ItemGroup::Bows, 19);
inline constexpr std::int16_t ArrowViperBow = ItemCode(ItemGroup::Bows, 20);
inline constexpr std::int16_t SylphWindBow = ItemCode(ItemGroup::Bows, 21);
inline constexpr std::int16_t SkullStaff = ItemCode(ItemGroup::Staffs, 0);
inline constexpr std::int16_t GordonStaff = ItemCode(ItemGroup::Staffs, 4);
inline constexpr std::int16_t LegendaryStaff = ItemCode(ItemGroup::Staffs, 5);
inline constexpr std::int16_t StaffOfRessurection = ItemCode(ItemGroup::Staffs, 6);
inline constexpr std::int16_t ChaosLightningStaff = ItemCode(ItemGroup::Staffs, 7);
inline constexpr std::int16_t StaffOfDestruction = ItemCode(ItemGroup::Staffs, 8);
inline constexpr std::int16_t DragonSoulStaff = ItemCode(ItemGroup::Staffs, 9);
inline constexpr std::int16_t DivineStaffOfArchangel = ItemCode(ItemGroup::Staffs, 10);
inline constexpr std::int16_t StaffOfKundun = ItemCode(ItemGroup::Staffs, 11);
inline constexpr std::int16_t GrandViperStaff = ItemCode(ItemGroup::Staffs, 12);
inline constexpr std::int16_t SerpentShield = ItemCode(ItemGroup::Shields, 11);
inline constexpr std::int16_t BronzeShield = ItemCode(ItemGroup::Shields, 12);
inline constexpr std::int16_t DragonShield = ItemCode(ItemGroup::Shields, 13);
inline constexpr std::int16_t LegendaryShield = ItemCode(ItemGroup::Shields, 14);
inline constexpr std::int16_t GrandSoulShield = ItemCode(ItemGroup::Shields, 15);
inline constexpr std::int16_t ElementalShield = ItemCode(ItemGroup::Shields, 16);
inline constexpr std::int16_t BronzeHelm = ItemCode(ItemGroup::Helms, 0);
inline constexpr std::int16_t PadHelm = ItemCode(ItemGroup::Helms, 2);
inline constexpr std::int16_t PlateHelm = ItemCode(ItemGroup::Helms, 9);
inline constexpr std::int16_t VineHelm = ItemCode(ItemGroup::Helms, 10);
inline constexpr std::int16_t SilkHelm = ItemCode(ItemGroup::Helms, 11);
inline constexpr std::int16_t WindHelm = ItemCode(ItemGroup::Helms, 12);
inline constexpr std::int16_t SpiritHelm = ItemCode(ItemGroup::Helms, 13);
inline constexpr std::int16_t DivineHelm = ItemCode(ItemGroup::Helms, 19);
inline constexpr std::int16_t RedSpiritHelm = ItemCode(ItemGroup::Helms, 24);
inline constexpr std::int16_t DragonKnightHelm = ItemCode(ItemGroup::Helms, 29);
inline constexpr std::int16_t VenomMistHelm = ItemCode(ItemGroup::Helms, 30);
inline constexpr std::int16_t SylpidrayHelm = ItemCode(ItemGroup::Helms, 31);
inline constexpr std::int16_t SunlightHelm = ItemCode(ItemGroup::Helms, 33);
inline constexpr std::int16_t PadArmor = ItemCode(ItemGroup::Armors, 2);
inline constexpr std::int16_t LegendaryArmor = ItemCode(ItemGroup::Armors, 3);
inline constexpr std::int16_t BoneArmor = ItemCode(ItemGroup::Armors, 4);
inline constexpr std::int16_t ScaleArmor = ItemCode(ItemGroup::Armors, 6);
inline constexpr std::int16_t BrassArmor = ItemCode(ItemGroup::Armors, 8);
inline constexpr std::int16_t PlateArmor = ItemCode(ItemGroup::Armors, 9);
inline constexpr std::int16_t StormCrowArmor = ItemCode(ItemGroup::Armors, 15);
inline constexpr std::int16_t ThunderHawkArmor = ItemCode(ItemGroup::Armors, 20);
inline constexpr std::int16_t HurricaneArmor = ItemCode(ItemGroup::Armors, 23);
inline constexpr std::int16_t DragonKnightArmor = ItemCode(ItemGroup::Armors, 29);
inline constexpr std::int16_t VenomMistArmor = ItemCode(ItemGroup::Armors, 30);
inline constexpr std::int16_t VolcanoArmor = ItemCode(ItemGroup::Armors, 32);
inline constexpr std::int16_t SunlightArmor = ItemCode(ItemGroup::Armors, 33);
inline constexpr std::int16_t PlatePants = ItemCode(ItemGroup::Pants, 9);
inline constexpr std::int16_t StormCrowPants = ItemCode(ItemGroup::Pants, 15);
inline constexpr std::int16_t GrandSoulPants = ItemCode(ItemGroup::Pants, 18);
inline constexpr std::int16_t DivinePants = ItemCode(ItemGroup::Pants, 19);
inline constexpr std::int16_t ThunderHawkPants = ItemCode(ItemGroup::Pants, 20);
inline constexpr std::int16_t DarkSoulPants = ItemCode(ItemGroup::Pants, 22);
inline constexpr std::int16_t HurricanePants = ItemCode(ItemGroup::Pants, 23);
inline constexpr std::int16_t RedSpiritPants = ItemCode(ItemGroup::Pants, 24);
inline constexpr std::int16_t DragonKnightPants = ItemCode(ItemGroup::Pants, 29);
inline constexpr std::int16_t SunlightPants = ItemCode(ItemGroup::Pants, 33);
inline constexpr std::int16_t PlateGloves = ItemCode(ItemGroup::Gloves, 9);
inline constexpr std::int16_t StormCrowGloves = ItemCode(ItemGroup::Gloves, 15);
inline constexpr std::int16_t DivineGloves = ItemCode(ItemGroup::Gloves, 19);
inline constexpr std::int16_t ThunderHawkGloves = ItemCode(ItemGroup::Gloves, 20);
inline constexpr std::int16_t HurricaneGloves = ItemCode(ItemGroup::Gloves, 23);
inline constexpr std::int16_t DragonKnightGloves = ItemCode(ItemGroup::Gloves, 29);
inline constexpr std::int16_t SunlightGloves = ItemCode(ItemGroup::Gloves, 33);
inline constexpr std::int16_t PlateBoots = ItemCode(ItemGroup::Boots, 9);
inline constexpr std::int16_t StormCrowBoots = ItemCode(ItemGroup::Boots, 15);
inline constexpr std::int16_t DivineBoots = ItemCode(ItemGroup::Boots, 19);
inline constexpr std::int16_t ThunderHawkBoots = ItemCode(ItemGroup::Boots, 20);
inline constexpr std::int16_t HurricaneBoots = ItemCode(ItemGroup::Boots, 23);
inline constexpr std::int16_t DragonKnightBoots = ItemCode(ItemGroup::Boots, 29);
inline constexpr std::int16_t SunlightBoots = ItemCode(ItemGroup::Boots, 33);
inline constexpr std::int16_t WingsOfElf = ItemCode(ItemGroup::Wings, 0);
inline constexpr std::int16_t WingsOfHeaven = ItemCode(ItemGroup::Wings, 1);
inline constexpr std::int16_t WingsOfSatan = ItemCode(ItemGroup::Wings, 2);
inline constexpr std::int16_t WingsOfSpirit = ItemCode(ItemGroup::Wings, 3);
inline constexpr std::int16_t WingsOfSoul = ItemCode(ItemGroup::Wings, 4);
inline constexpr std::int16_t WingsOfDragon = ItemCode(ItemGroup::Wings, 5);
inline constexpr std::int16_t WingsOfDarkness = ItemCode(ItemGroup::Wings, 6);
inline constexpr std::int16_t OrbOfTwistingSlash = ItemCode(ItemGroup::Wings, 7);
inline constexpr std::int16_t HealingOrb = ItemCode(ItemGroup::Wings, 8);
inline constexpr std::int16_t OrbOfGreaterDefence = ItemCode(ItemGroup::Wings, 9);
inline constexpr std::int16_t OrbOfGreaterDamage = ItemCode(ItemGroup::Wings, 10);
inline constexpr std::int16_t OrbOfSummoning = ItemCode(ItemGroup::Wings, 11);
inline constexpr std::int16_t OrbOfRagefulBlow = ItemCode(ItemGroup::Wings, 12);
inline constexpr std::int16_t OrbOfGreaterFortitude = ItemCode(ItemGroup::Wings, 14);
inline constexpr std::int16_t JewelOfChaos = ItemCode(ItemGroup::Wings, 15);
inline constexpr std::int16_t OrbOfFireSlash = ItemCode(ItemGroup::Wings, 16);
inline constexpr std::int16_t OrbOfDeathStab = ItemCode(ItemGroup::Wings, 19);
inline constexpr std::int16_t ScrollOfFireBurst = ItemCode(ItemGroup::Wings, 21);
inline constexpr std::int16_t ScrollOfSummon = ItemCode(ItemGroup::Wings, 22);
inline constexpr std::int16_t ScrollOfCriticalDamage = ItemCode(ItemGroup::Wings, 23);
inline constexpr std::int16_t ScrollOfElectricSpark = ItemCode(ItemGroup::Wings, 24);
inline constexpr std::int16_t JewelOfBlessPlus1 = ItemCode(ItemGroup::Wings, 30);
inline constexpr std::int16_t JewelOfSoulPlus1 = ItemCode(ItemGroup::Wings, 31);
// Item.bmd spells it "Gaurdian Angel".
inline constexpr std::int16_t GuardianAngel = ItemCode(ItemGroup::Helpers, 0);
inline constexpr std::int16_t Imp = ItemCode(ItemGroup::Helpers, 1);
inline constexpr std::int16_t HornOfUnilia = ItemCode(ItemGroup::Helpers, 2);
inline constexpr std::int16_t HornOfDinorant = ItemCode(ItemGroup::Helpers, 3);
inline constexpr std::int16_t DarkHorse = ItemCode(ItemGroup::Helpers, 4);
inline constexpr std::int16_t DarkRaven = ItemCode(ItemGroup::Helpers, 5);
// Item.bmd calls it "Contract(Summon)".
inline constexpr std::int16_t ContractSummon = ItemCode(ItemGroup::Helpers, 7);
inline constexpr std::int16_t RingOfIce = ItemCode(ItemGroup::Helpers, 8);
inline constexpr std::int16_t RingOfPoison = ItemCode(ItemGroup::Helpers, 9);
inline constexpr std::int16_t TransformationRing = ItemCode(ItemGroup::Helpers, 10);
// Item.bmd calls it "Order(Guardian/Life Stone)".
inline constexpr std::int16_t OrderGuardianLifeStone = ItemCode(ItemGroup::Helpers, 11);
inline constexpr std::int16_t PendantOfLightning = ItemCode(ItemGroup::Helpers, 12);
inline constexpr std::int16_t PendantOfFire = ItemCode(ItemGroup::Helpers, 13);
inline constexpr std::int16_t BlueFeather = ItemCode(ItemGroup::Helpers, 14);
inline constexpr std::int16_t Fruit = ItemCode(ItemGroup::Helpers, 15);
inline constexpr std::int16_t ScrollOfArchangel = ItemCode(ItemGroup::Helpers, 16);
inline constexpr std::int16_t BloodBone = ItemCode(ItemGroup::Helpers, 17);
inline constexpr std::int16_t InvisibilityCloak = ItemCode(ItemGroup::Helpers, 18);
inline constexpr std::int16_t AbsoluteWeaponOfArchangel = ItemCode(ItemGroup::Helpers, 19);
inline constexpr std::int16_t WizardsRing = ItemCode(ItemGroup::Helpers, 20);
inline constexpr std::int16_t RingOfFire = ItemCode(ItemGroup::Helpers, 21);
inline constexpr std::int16_t RingOfMagic = ItemCode(ItemGroup::Helpers, 24);
// Item.bmd calls it "Ring of Ice", like 13:8.
inline constexpr std::int16_t PendantOfIce = ItemCode(ItemGroup::Helpers, 25);
inline constexpr std::int16_t PendantOfWater = ItemCode(ItemGroup::Helpers, 27);
inline constexpr std::int16_t PendantOfAbility = ItemCode(ItemGroup::Helpers, 28);
inline constexpr std::int16_t ArmorOfGuardman = ItemCode(ItemGroup::Helpers, 29);
inline constexpr std::int16_t CapeOfLord = ItemCode(ItemGroup::Helpers, 30);
inline constexpr std::int16_t Spirit = ItemCode(ItemGroup::Helpers, 31);
// Item.bmd names 13:32 to 13:36 in Chinese (gb2312): "破烂的铠甲" (tattered armor), "女神的祝福" (goddess's blessing),
// "猛兽的脚甲" (beast's foot armor), "角的碎片" (fragment of horn) and "折断的角" (broken horn).
inline constexpr std::int16_t SplinterOfArmor = ItemCode(ItemGroup::Helpers, 32);
inline constexpr std::int16_t BlessOfGuardian = ItemCode(ItemGroup::Helpers, 33);
inline constexpr std::int16_t ClawOfBeast = ItemCode(ItemGroup::Helpers, 34);
inline constexpr std::int16_t FragmentOfHorn = ItemCode(ItemGroup::Helpers, 35);
inline constexpr std::int16_t BrokenHorn = ItemCode(ItemGroup::Helpers, 36);
inline constexpr std::int16_t HornOfDoom = ItemCode(ItemGroup::Helpers, 37);
inline constexpr std::int16_t Apple = ItemCode(ItemGroup::Potions, 0);
inline constexpr std::int16_t SmallHealingPotion = ItemCode(ItemGroup::Potions, 1);
inline constexpr std::int16_t LargeHealingPotion = ItemCode(ItemGroup::Potions, 3);
inline constexpr std::int16_t SmallManaPotion = ItemCode(ItemGroup::Potions, 4);
inline constexpr std::int16_t LargeManaPotion = ItemCode(ItemGroup::Potions, 6);
inline constexpr std::int16_t SiegePotion = ItemCode(ItemGroup::Potions, 7);
inline constexpr std::int16_t Antidote = ItemCode(ItemGroup::Potions, 8);
inline constexpr std::int16_t Ale = ItemCode(ItemGroup::Potions, 9);
inline constexpr std::int16_t TownPortalScroll = ItemCode(ItemGroup::Potions, 10);
inline constexpr std::int16_t BoxOfLuck = ItemCode(ItemGroup::Potions, 11);
inline constexpr std::int16_t Heart = ItemCode(ItemGroup::Potions, 12);
inline constexpr std::int16_t JewelOfBless = ItemCode(ItemGroup::Potions, 13);
inline constexpr std::int16_t JewelOfSoul = ItemCode(ItemGroup::Potions, 14);
inline constexpr std::int16_t Zen = ItemCode(ItemGroup::Potions, 15);
inline constexpr std::int16_t JewelOfLife = ItemCode(ItemGroup::Potions, 16);
inline constexpr std::int16_t DevilsEye = ItemCode(ItemGroup::Potions, 17);
inline constexpr std::int16_t DevilsKey = ItemCode(ItemGroup::Potions, 18);
inline constexpr std::int16_t DevilsInvitation = ItemCode(ItemGroup::Potions, 19);
inline constexpr std::int16_t RemedyOfLove = ItemCode(ItemGroup::Potions, 20);
inline constexpr std::int16_t Rena = ItemCode(ItemGroup::Potions, 21);
inline constexpr std::int16_t JewelOfCreation = ItemCode(ItemGroup::Potions, 22);
inline constexpr std::int16_t ScrollOfTheEmperor = ItemCode(ItemGroup::Potions, 23);
inline constexpr std::int16_t BrokenSword = ItemCode(ItemGroup::Potions, 24);
inline constexpr std::int16_t TearOfElf = ItemCode(ItemGroup::Potions, 25);
inline constexpr std::int16_t SoulShardOfWizard = ItemCode(ItemGroup::Potions, 26);
inline constexpr std::int16_t LostMap = ItemCode(ItemGroup::Potions, 28);
inline constexpr std::int16_t SymbolOfKundun = ItemCode(ItemGroup::Potions, 29);
inline constexpr std::int16_t JewelOfGuardian = ItemCode(ItemGroup::Potions, 31);
// Item.bmd spells it "Scroll of Posion".
inline constexpr std::int16_t ScrollOfPoison = ItemCode(ItemGroup::Scrolls, 0);
inline constexpr std::int16_t ScrollOfTeleport = ItemCode(ItemGroup::Scrolls, 5);
inline constexpr std::int16_t ScrollOfTeleportAlly = ItemCode(ItemGroup::Scrolls, 14);
inline constexpr std::int16_t ScrollOfSoulBarrier = ItemCode(ItemGroup::Scrolls, 15);
inline constexpr std::int16_t ScrollOfDecay = ItemCode(ItemGroup::Scrolls, 16);
} // namespace ItemCodes

// Their models: 0x1c15 is the Rena's code and the Horn of Dinorant's model.
namespace ItemModels
{
inline constexpr std::int16_t Katana = ModelOf(ItemCodes::Katana);
inline constexpr std::int16_t SwordOfAssassin = ModelOf(ItemCodes::SwordOfAssassin);
inline constexpr std::int16_t Blade = ModelOf(ItemCodes::Blade);
inline constexpr std::int16_t Gladius = ModelOf(ItemCodes::Gladius);
inline constexpr std::int16_t Falchion = ModelOf(ItemCodes::Falchion);
inline constexpr std::int16_t SerpentSword = ModelOf(ItemCodes::SerpentSword);
inline constexpr std::int16_t SwordOfSalamander = ModelOf(ItemCodes::SwordOfSalamander);
inline constexpr std::int16_t LightSaber = ModelOf(ItemCodes::LightSaber);
inline constexpr std::int16_t LegendarySword = ModelOf(ItemCodes::LegendarySword);
inline constexpr std::int16_t HeliacalSword = ModelOf(ItemCodes::HeliacalSword);
inline constexpr std::int16_t DoubleBlade = ModelOf(ItemCodes::DoubleBlade);
inline constexpr std::int16_t LightningSword = ModelOf(ItemCodes::LightningSword);
inline constexpr std::int16_t DarkBreaker = ModelOf(ItemCodes::DarkBreaker);
inline constexpr std::int16_t ThunderBlade = ModelOf(ItemCodes::ThunderBlade);
inline constexpr std::int16_t DivineSwordOfArchangel = ModelOf(ItemCodes::DivineSwordOfArchangel);
inline constexpr std::int16_t KnightBlade = ModelOf(ItemCodes::KnightBlade);
inline constexpr std::int16_t DarkReignBlade = ModelOf(ItemCodes::DarkReignBlade);
inline constexpr std::int16_t BoneBlade = ModelOf(ItemCodes::BoneBlade);
inline constexpr std::int16_t ExplosionBlade = ModelOf(ItemCodes::ExplosionBlade);
inline constexpr std::int16_t RuneBlade = ModelOf(ItemCodes::RuneBlade);
inline constexpr std::int16_t Tomahawk = ModelOf(ItemCodes::Tomahawk);
inline constexpr std::int16_t BattleAxe = ModelOf(ItemCodes::BattleAxe);
inline constexpr std::int16_t Flaid = ModelOf(ItemCodes::Flaid);
inline constexpr std::int16_t CrystalMorningStar = ModelOf(ItemCodes::CrystalMorningStar);
inline constexpr std::int16_t CrystalSword = ModelOf(ItemCodes::CrystalSword);
inline constexpr std::int16_t ChaosDragonAxe = ModelOf(ItemCodes::ChaosDragonAxe);
inline constexpr std::int16_t BattleScepter = ModelOf(ItemCodes::BattleScepter);
inline constexpr std::int16_t MasterScepter = ModelOf(ItemCodes::MasterScepter);
inline constexpr std::int16_t GreatScepter = ModelOf(ItemCodes::GreatScepter);
inline constexpr std::int16_t LordScepter = ModelOf(ItemCodes::LordScepter);
inline constexpr std::int16_t GreatLordScepter = ModelOf(ItemCodes::GreatLordScepter);
inline constexpr std::int16_t DivineScepterOfArchangel = ModelOf(ItemCodes::DivineScepterOfArchangel);
inline constexpr std::int16_t SoleyScepter = ModelOf(ItemCodes::SoleyScepter);
inline constexpr std::int16_t LightSpear = ModelOf(ItemCodes::LightSpear);
inline constexpr std::int16_t Spear = ModelOf(ItemCodes::Spear);
inline constexpr std::int16_t DragonLance = ModelOf(ItemCodes::DragonLance);
inline constexpr std::int16_t SerpentSpear = ModelOf(ItemCodes::SerpentSpear);
inline constexpr std::int16_t DoublePoleaxe = ModelOf(ItemCodes::DoublePoleaxe);
inline constexpr std::int16_t BillOfBalrog = ModelOf(ItemCodes::BillOfBalrog);
inline constexpr std::int16_t DragonSpear = ModelOf(ItemCodes::DragonSpear);
inline constexpr std::int16_t ElvenBow = ModelOf(ItemCodes::ElvenBow);
inline constexpr std::int16_t BattleBow = ModelOf(ItemCodes::BattleBow);
inline constexpr std::int16_t TigerBow = ModelOf(ItemCodes::TigerBow);
inline constexpr std::int16_t SilverBow = ModelOf(ItemCodes::SilverBow);
inline constexpr std::int16_t ChaosNatureBow = ModelOf(ItemCodes::ChaosNatureBow);
inline constexpr std::int16_t Bolt = ModelOf(ItemCodes::Bolt);
inline constexpr std::int16_t Crossbow = ModelOf(ItemCodes::Crossbow);
inline constexpr std::int16_t GoldenCrossbow = ModelOf(ItemCodes::GoldenCrossbow);
inline constexpr std::int16_t BlueWingCrossbow = ModelOf(ItemCodes::BlueWingCrossbow);
inline constexpr std::int16_t AquaGoldCrossbow = ModelOf(ItemCodes::AquaGoldCrossbow);
inline constexpr std::int16_t Arrow = ModelOf(ItemCodes::Arrow);
inline constexpr std::int16_t SaintCrossbow = ModelOf(ItemCodes::SaintCrossbow);
inline constexpr std::int16_t CelestialBow = ModelOf(ItemCodes::CelestialBow);
inline constexpr std::int16_t DivineCrossbowOfArchangel = ModelOf(ItemCodes::DivineCrossbowOfArchangel);
inline constexpr std::int16_t GreatReignCrossbow = ModelOf(ItemCodes::GreatReignCrossbow);
inline constexpr std::int16_t ArrowViperBow = ModelOf(ItemCodes::ArrowViperBow);
inline constexpr std::int16_t SylphWindBow = ModelOf(ItemCodes::SylphWindBow);
inline constexpr std::int16_t SkullStaff = ModelOf(ItemCodes::SkullStaff);
inline constexpr std::int16_t GordonStaff = ModelOf(ItemCodes::GordonStaff);
inline constexpr std::int16_t LegendaryStaff = ModelOf(ItemCodes::LegendaryStaff);
inline constexpr std::int16_t StaffOfRessurection = ModelOf(ItemCodes::StaffOfRessurection);
inline constexpr std::int16_t ChaosLightningStaff = ModelOf(ItemCodes::ChaosLightningStaff);
inline constexpr std::int16_t StaffOfDestruction = ModelOf(ItemCodes::StaffOfDestruction);
inline constexpr std::int16_t DragonSoulStaff = ModelOf(ItemCodes::DragonSoulStaff);
inline constexpr std::int16_t DivineStaffOfArchangel = ModelOf(ItemCodes::DivineStaffOfArchangel);
inline constexpr std::int16_t StaffOfKundun = ModelOf(ItemCodes::StaffOfKundun);
inline constexpr std::int16_t GrandViperStaff = ModelOf(ItemCodes::GrandViperStaff);
inline constexpr std::int16_t SerpentShield = ModelOf(ItemCodes::SerpentShield);
inline constexpr std::int16_t BronzeShield = ModelOf(ItemCodes::BronzeShield);
inline constexpr std::int16_t DragonShield = ModelOf(ItemCodes::DragonShield);
inline constexpr std::int16_t LegendaryShield = ModelOf(ItemCodes::LegendaryShield);
inline constexpr std::int16_t GrandSoulShield = ModelOf(ItemCodes::GrandSoulShield);
inline constexpr std::int16_t ElementalShield = ModelOf(ItemCodes::ElementalShield);
inline constexpr std::int16_t BronzeHelm = ModelOf(ItemCodes::BronzeHelm);
inline constexpr std::int16_t PadHelm = ModelOf(ItemCodes::PadHelm);
inline constexpr std::int16_t PlateHelm = ModelOf(ItemCodes::PlateHelm);
inline constexpr std::int16_t VineHelm = ModelOf(ItemCodes::VineHelm);
inline constexpr std::int16_t SilkHelm = ModelOf(ItemCodes::SilkHelm);
inline constexpr std::int16_t WindHelm = ModelOf(ItemCodes::WindHelm);
inline constexpr std::int16_t SpiritHelm = ModelOf(ItemCodes::SpiritHelm);
inline constexpr std::int16_t DivineHelm = ModelOf(ItemCodes::DivineHelm);
inline constexpr std::int16_t RedSpiritHelm = ModelOf(ItemCodes::RedSpiritHelm);
inline constexpr std::int16_t VenomMistHelm = ModelOf(ItemCodes::VenomMistHelm);
inline constexpr std::int16_t SylpidrayHelm = ModelOf(ItemCodes::SylpidrayHelm);
inline constexpr std::int16_t PlateArmor = ModelOf(ItemCodes::PlateArmor);
inline constexpr std::int16_t StormCrowArmor = ModelOf(ItemCodes::StormCrowArmor);
inline constexpr std::int16_t ThunderHawkArmor = ModelOf(ItemCodes::ThunderHawkArmor);
inline constexpr std::int16_t HurricaneArmor = ModelOf(ItemCodes::HurricaneArmor);
inline constexpr std::int16_t DragonKnightArmor = ModelOf(ItemCodes::DragonKnightArmor);
inline constexpr std::int16_t VenomMistArmor = ModelOf(ItemCodes::VenomMistArmor);
inline constexpr std::int16_t VolcanoArmor = ModelOf(ItemCodes::VolcanoArmor);
inline constexpr std::int16_t PlatePants = ModelOf(ItemCodes::PlatePants);
inline constexpr std::int16_t StormCrowPants = ModelOf(ItemCodes::StormCrowPants);
inline constexpr std::int16_t GrandSoulPants = ModelOf(ItemCodes::GrandSoulPants);
inline constexpr std::int16_t DivinePants = ModelOf(ItemCodes::DivinePants);
inline constexpr std::int16_t ThunderHawkPants = ModelOf(ItemCodes::ThunderHawkPants);
inline constexpr std::int16_t DarkSoulPants = ModelOf(ItemCodes::DarkSoulPants);
inline constexpr std::int16_t HurricanePants = ModelOf(ItemCodes::HurricanePants);
inline constexpr std::int16_t RedSpiritPants = ModelOf(ItemCodes::RedSpiritPants);
inline constexpr std::int16_t PlateGloves = ModelOf(ItemCodes::PlateGloves);
inline constexpr std::int16_t StormCrowGloves = ModelOf(ItemCodes::StormCrowGloves);
inline constexpr std::int16_t DivineGloves = ModelOf(ItemCodes::DivineGloves);
inline constexpr std::int16_t ThunderHawkGloves = ModelOf(ItemCodes::ThunderHawkGloves);
inline constexpr std::int16_t HurricaneGloves = ModelOf(ItemCodes::HurricaneGloves);
inline constexpr std::int16_t PlateBoots = ModelOf(ItemCodes::PlateBoots);
inline constexpr std::int16_t StormCrowBoots = ModelOf(ItemCodes::StormCrowBoots);
inline constexpr std::int16_t DivineBoots = ModelOf(ItemCodes::DivineBoots);
inline constexpr std::int16_t ThunderHawkBoots = ModelOf(ItemCodes::ThunderHawkBoots);
inline constexpr std::int16_t HurricaneBoots = ModelOf(ItemCodes::HurricaneBoots);
inline constexpr std::int16_t DragonKnightBoots = ModelOf(ItemCodes::DragonKnightBoots);
inline constexpr std::int16_t SunlightBoots = ModelOf(ItemCodes::SunlightBoots);
inline constexpr std::int16_t WingsOfElf = ModelOf(ItemCodes::WingsOfElf);
inline constexpr std::int16_t WingsOfSatan = ModelOf(ItemCodes::WingsOfSatan);
inline constexpr std::int16_t WingsOfSpirit = ModelOf(ItemCodes::WingsOfSpirit);
inline constexpr std::int16_t WingsOfSoul = ModelOf(ItemCodes::WingsOfSoul);
inline constexpr std::int16_t WingsOfDragon = ModelOf(ItemCodes::WingsOfDragon);
inline constexpr std::int16_t WingsOfDarkness = ModelOf(ItemCodes::WingsOfDarkness);
inline constexpr std::int16_t OrbOfTwistingSlash = ModelOf(ItemCodes::OrbOfTwistingSlash);
inline constexpr std::int16_t HealingOrb = ModelOf(ItemCodes::HealingOrb);
inline constexpr std::int16_t OrbOfGreaterDefence = ModelOf(ItemCodes::OrbOfGreaterDefence);
inline constexpr std::int16_t OrbOfGreaterDamage = ModelOf(ItemCodes::OrbOfGreaterDamage);
inline constexpr std::int16_t OrbOfSummoning = ModelOf(ItemCodes::OrbOfSummoning);
inline constexpr std::int16_t OrbOfRagefulBlow = ModelOf(ItemCodes::OrbOfRagefulBlow);
inline constexpr std::int16_t OrbOfGreaterFortitude = ModelOf(ItemCodes::OrbOfGreaterFortitude);
inline constexpr std::int16_t JewelOfChaos = ModelOf(ItemCodes::JewelOfChaos);
inline constexpr std::int16_t OrbOfFireSlash = ModelOf(ItemCodes::OrbOfFireSlash);
inline constexpr std::int16_t OrbOfDeathStab = ModelOf(ItemCodes::OrbOfDeathStab);
inline constexpr std::int16_t ScrollOfFireBurst = ModelOf(ItemCodes::ScrollOfFireBurst);
inline constexpr std::int16_t ScrollOfSummon = ModelOf(ItemCodes::ScrollOfSummon);
inline constexpr std::int16_t ScrollOfCriticalDamage = ModelOf(ItemCodes::ScrollOfCriticalDamage);
inline constexpr std::int16_t ScrollOfElectricSpark = ModelOf(ItemCodes::ScrollOfElectricSpark);
inline constexpr std::int16_t JewelOfBlessPlus1 = ModelOf(ItemCodes::JewelOfBlessPlus1);
inline constexpr std::int16_t JewelOfSoulPlus1 = ModelOf(ItemCodes::JewelOfSoulPlus1);
inline constexpr std::int16_t GuardianAngel = ModelOf(ItemCodes::GuardianAngel);
inline constexpr std::int16_t Imp = ModelOf(ItemCodes::Imp);
inline constexpr std::int16_t HornOfUnilia = ModelOf(ItemCodes::HornOfUnilia);
inline constexpr std::int16_t HornOfDinorant = ModelOf(ItemCodes::HornOfDinorant);
inline constexpr std::int16_t DarkHorse = ModelOf(ItemCodes::DarkHorse);
inline constexpr std::int16_t DarkRaven = ModelOf(ItemCodes::DarkRaven);
inline constexpr std::int16_t ContractSummon = ModelOf(ItemCodes::ContractSummon);
inline constexpr std::int16_t TransformationRing = ModelOf(ItemCodes::TransformationRing);
inline constexpr std::int16_t OrderGuardianLifeStone = ModelOf(ItemCodes::OrderGuardianLifeStone);
inline constexpr std::int16_t PendantOfLightning = ModelOf(ItemCodes::PendantOfLightning);
inline constexpr std::int16_t BlueFeather = ModelOf(ItemCodes::BlueFeather);
inline constexpr std::int16_t Fruit = ModelOf(ItemCodes::Fruit);
inline constexpr std::int16_t ScrollOfArchangel = ModelOf(ItemCodes::ScrollOfArchangel);
inline constexpr std::int16_t BloodBone = ModelOf(ItemCodes::BloodBone);
inline constexpr std::int16_t InvisibilityCloak = ModelOf(ItemCodes::InvisibilityCloak);
inline constexpr std::int16_t AbsoluteWeaponOfArchangel = ModelOf(ItemCodes::AbsoluteWeaponOfArchangel);
inline constexpr std::int16_t RingOfFire = ModelOf(ItemCodes::RingOfFire);
inline constexpr std::int16_t RingOfMagic = ModelOf(ItemCodes::RingOfMagic);
inline constexpr std::int16_t PendantOfIce = ModelOf(ItemCodes::PendantOfIce);
inline constexpr std::int16_t ArmorOfGuardman = ModelOf(ItemCodes::ArmorOfGuardman);
inline constexpr std::int16_t CapeOfLord = ModelOf(ItemCodes::CapeOfLord);
inline constexpr std::int16_t Spirit = ModelOf(ItemCodes::Spirit);
inline constexpr std::int16_t SplinterOfArmor = ModelOf(ItemCodes::SplinterOfArmor);
inline constexpr std::int16_t BlessOfGuardian = ModelOf(ItemCodes::BlessOfGuardian);
inline constexpr std::int16_t ClawOfBeast = ModelOf(ItemCodes::ClawOfBeast);
inline constexpr std::int16_t FragmentOfHorn = ModelOf(ItemCodes::FragmentOfHorn);
inline constexpr std::int16_t BrokenHorn = ModelOf(ItemCodes::BrokenHorn);
inline constexpr std::int16_t HornOfDoom = ModelOf(ItemCodes::HornOfDoom);
inline constexpr std::int16_t Apple = ModelOf(ItemCodes::Apple);
inline constexpr std::int16_t SmallHealingPotion = ModelOf(ItemCodes::SmallHealingPotion);
inline constexpr std::int16_t LargeManaPotion = ModelOf(ItemCodes::LargeManaPotion);
inline constexpr std::int16_t SiegePotion = ModelOf(ItemCodes::SiegePotion);
inline constexpr std::int16_t BoxOfLuck = ModelOf(ItemCodes::BoxOfLuck);
inline constexpr std::int16_t Heart = ModelOf(ItemCodes::Heart);
inline constexpr std::int16_t JewelOfBless = ModelOf(ItemCodes::JewelOfBless);
inline constexpr std::int16_t JewelOfSoul = ModelOf(ItemCodes::JewelOfSoul);
inline constexpr std::int16_t Zen = ModelOf(ItemCodes::Zen);
inline constexpr std::int16_t JewelOfLife = ModelOf(ItemCodes::JewelOfLife);
inline constexpr std::int16_t DevilsEye = ModelOf(ItemCodes::DevilsEye);
inline constexpr std::int16_t DevilsKey = ModelOf(ItemCodes::DevilsKey);
inline constexpr std::int16_t DevilsInvitation = ModelOf(ItemCodes::DevilsInvitation);
inline constexpr std::int16_t RemedyOfLove = ModelOf(ItemCodes::RemedyOfLove);
inline constexpr std::int16_t Rena = ModelOf(ItemCodes::Rena);
inline constexpr std::int16_t JewelOfCreation = ModelOf(ItemCodes::JewelOfCreation);
inline constexpr std::int16_t ScrollOfTheEmperor = ModelOf(ItemCodes::ScrollOfTheEmperor);
inline constexpr std::int16_t BrokenSword = ModelOf(ItemCodes::BrokenSword);
inline constexpr std::int16_t TearOfElf = ModelOf(ItemCodes::TearOfElf);
inline constexpr std::int16_t SoulShardOfWizard = ModelOf(ItemCodes::SoulShardOfWizard);
inline constexpr std::int16_t LostMap = ModelOf(ItemCodes::LostMap);
inline constexpr std::int16_t SymbolOfKundun = ModelOf(ItemCodes::SymbolOfKundun);
inline constexpr std::int16_t JewelOfGuardian = ModelOf(ItemCodes::JewelOfGuardian);
inline constexpr std::int16_t ScrollOfPoison = ModelOf(ItemCodes::ScrollOfPoison);

// The models past Item.bmd's codes, named by the file each loads (Tables/PlayerModels.cpp, 0x610faa..0x61155f).
inline constexpr std::int16_t Event02 = 0x223a;
inline constexpr std::int16_t Event03 = 0x223b;
inline constexpr std::int16_t MagicBox02 = 0x223e;
inline constexpr std::int16_t MagicBox04 = 0x223f;
inline constexpr std::int16_t MagicBox05 = 0x2240;
inline constexpr std::int16_t Beer02 = 0x2241;
inline constexpr std::int16_t MagicBox06 = 0x2242;
inline constexpr std::int16_t MagicBox07 = 0x2243;
inline constexpr std::int16_t MagicBox08 = 0x2244;
inline constexpr std::int16_t EventBloodCastle03 = 0x2245;
inline constexpr std::int16_t QuestItem3rd00 = 0x2246;
inline constexpr std::int16_t QuestItem3rd01 = 0x2247;
inline constexpr std::int16_t RingOfLordEvent00 = 0x2248;
inline constexpr std::int16_t MagicRing00 = 0x2249;
inline constexpr std::int16_t DarkLordSleeve = 0x224a;
inline constexpr std::int16_t LifeStoneItem = 0x224c;
} // namespace ItemModels

// The bows the left hand shoots with: 0x800..0x806, 0x811, 0x814 and 0x815.
[[nodiscard]] constexpr bool IsBowCode(std::int32_t code) noexcept
{
    return (code >= FirstCodeOf(ItemGroup::Bows) && code < ItemCodes::Bolt) || code == ItemCodes::CelestialBow ||
           code == ItemCodes::ArrowViperBow || code == ItemCodes::SylphWindBow;
}

[[nodiscard]] constexpr bool IsBowModel(std::int32_t model) noexcept
{
    return IsBowCode(model - FirstItemModel);
}

// The crossbows the right hand shoots with: 0x808..0x80e, 0x810 and 0x812..0x9ff.
[[nodiscard]] constexpr bool IsCrossbowCode(std::int32_t code) noexcept
{
    return (code >= ItemCodes::Crossbow && code < ItemCodes::Arrow) || code == ItemCodes::SaintCrossbow ||
           (code >= ItemCodes::DivineCrossbowOfArchangel && IsCodeIn(ItemGroup::Bows, code));
}

[[nodiscard]] constexpr bool IsCrossbowModel(std::int32_t model) noexcept
{
    return IsCrossbowCode(model - FirstItemModel);
}

// The older checks' crossbows: the group from the Crossbow on but the Arrows, so 0x811 too.
[[nodiscard]] constexpr bool IsCrossbowOrLaterCode(std::int32_t code) noexcept
{
    return code >= ItemCodes::Crossbow && code != ItemCodes::Arrow && IsCodeIn(ItemGroup::Bows, code);
}

[[nodiscard]] constexpr bool IsCrossbowOrLaterModel(std::int32_t model) noexcept
{
    return IsCrossbowOrLaterCode(model - FirstItemModel);
}

// The Divine weapons of Archangel: the sword, the crossbow, the staff and the scepter.
[[nodiscard]] constexpr bool IsArchangelWeaponCode(std::int32_t code) noexcept
{
    return code == ItemCodes::DivineSwordOfArchangel || code == ItemCodes::DivineCrossbowOfArchangel ||
           code == ItemCodes::DivineStaffOfArchangel || code == ItemCodes::DivineScepterOfArchangel;
}

[[nodiscard]] constexpr bool IsArchangelWeaponModel(std::int32_t model) noexcept
{
    return IsArchangelWeaponCode(model - FirstItemModel);
}

// The Absolute Weapon of Archangel's three forms, by its level: the staff, the sword and the crossbow.
inline constexpr std::array<std::int16_t, 3> AbsoluteWeaponModels{
    ItemModels::DivineStaffOfArchangel, ItemModels::DivineSwordOfArchangel, ItemModels::DivineCrossbowOfArchangel};
} // namespace Client::Tables
