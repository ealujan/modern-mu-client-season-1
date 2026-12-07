#pragma once

#include "Tables/ModelSlot.h"

#include <array>
#include <cstdint>

// An item's identity: its group and index in Item.bmd, its code (group * 512 + index) and its model, the code plus
// 0x212 (0x60ff50). The code and the model are types of their own (ADR 0031).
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

// An Item.bmd row, extended from the stored word as each site reads it: ItemCode{id} without its sign, SignedItemCode
// with it.
enum class ItemCode : std::int32_t
{
};

[[nodiscard]] constexpr std::int32_t Number(ItemCode code) noexcept
{
    return static_cast<std::int32_t>(code);
}

// The word a stored field keeps: the low 16 bits.
[[nodiscard]] constexpr std::uint16_t Word(ItemCode code) noexcept
{
    return static_cast<std::uint16_t>(Number(code));
}

// The same word in a field that keeps it signed.
[[nodiscard]] constexpr std::int16_t SignedWord(ItemCode code) noexcept
{
    return static_cast<std::int16_t>(Word(code));
}

// 0x60ff50: an item's model is 0x212 plus 512 per group plus its index, the word the loader and the equipment store.
inline constexpr std::uint16_t FirstItemModel = 0x212;
inline constexpr std::uint16_t ItemModelsPerGroup = 512;
[[nodiscard]] constexpr std::uint16_t ItemModel(std::uint8_t group, std::uint16_t index)
{
    return static_cast<std::uint16_t>(FirstItemModel + group * ItemModelsPerGroup + index);
}

[[nodiscard]] constexpr ItemCode ItemCodeOf(ItemGroup group, std::int32_t index) noexcept
{
    return ItemCode{static_cast<std::int16_t>(static_cast<std::int32_t>(group) * ItemModelsPerGroup + index)};
}

inline constexpr ItemCode ItemCodesEnd{0x2000};

// The MOVSX of a stored id: an empty slot, 0xffff, reads as -1.
[[nodiscard]] constexpr ItemCode SignedItemCode(std::uint16_t id) noexcept
{
    return ItemCode{static_cast<std::int16_t>(id)};
}

// An empty slot: the stored id 0xffff (Kernel::EmptyOwnItemId) read without the sign, and with it.
inline constexpr ItemCode NoItem{0xffff};
inline constexpr ItemCode SignedNoItem{-1};

[[nodiscard]] constexpr ModelSlot ModelOf(ItemCode code) noexcept
{
    return ModelSlot{Number(code) + FirstItemModel};
}

// The code whose Item.bmd row a model reads (model - 0x212).
[[nodiscard]] constexpr ItemCode ItemCodeOfModel(ModelSlot model) noexcept
{
    return ItemCode{Number(model) - FirstItemModel};
}

// A group ends where the next one starts.
[[nodiscard]] constexpr ItemCode FirstCodeOf(ItemGroup group) noexcept
{
    return ItemCodeOf(group, 0);
}

[[nodiscard]] constexpr ItemCode LastCodeOf(ItemGroup group) noexcept
{
    return ItemCodeOf(group, ItemModelsPerGroup - 1);
}

[[nodiscard]] constexpr ModelSlot FirstModelOf(ItemGroup group) noexcept
{
    return ModelOf(FirstCodeOf(group));
}

// Whether `code` lies from `first` to `last`, both included, as the original's two compares.
[[nodiscard]] constexpr bool InClosedRange(ItemCode code, ItemCode first, ItemCode last) noexcept
{
    return code >= first && code <= last;
}

// Half-open over the group, on a value the caller has already read signed or unsigned.
[[nodiscard]] constexpr bool IsCodeIn(ItemGroup group, ItemCode code) noexcept
{
    return Number(code) >= Number(FirstCodeOf(group)) && Number(code) < Number(FirstCodeOf(group)) + ItemModelsPerGroup;
}

[[nodiscard]] constexpr bool IsModelIn(ItemGroup group, ModelSlot model) noexcept
{
    return IsCodeIn(group, ItemCodeOfModel(model));
}

// The items, by their Item.bmd names.
namespace ItemCodes
{
inline constexpr ItemCode Katana = ItemCodeOf(ItemGroup::Swords, 3);
inline constexpr ItemCode SwordOfAssassin = ItemCodeOf(ItemGroup::Swords, 4);
inline constexpr ItemCode Blade = ItemCodeOf(ItemGroup::Swords, 5);
inline constexpr ItemCode Gladius = ItemCodeOf(ItemGroup::Swords, 6);
inline constexpr ItemCode Falchion = ItemCodeOf(ItemGroup::Swords, 7);
inline constexpr ItemCode SerpentSword = ItemCodeOf(ItemGroup::Swords, 8);
inline constexpr ItemCode SwordOfSalamander = ItemCodeOf(ItemGroup::Swords, 9);
inline constexpr ItemCode LightSaber = ItemCodeOf(ItemGroup::Swords, 10);
inline constexpr ItemCode LegendarySword = ItemCodeOf(ItemGroup::Swords, 11);
inline constexpr ItemCode HeliacalSword = ItemCodeOf(ItemGroup::Swords, 12);
inline constexpr ItemCode DoubleBlade = ItemCodeOf(ItemGroup::Swords, 13);
inline constexpr ItemCode LightningSword = ItemCodeOf(ItemGroup::Swords, 14);
inline constexpr ItemCode DarkBreaker = ItemCodeOf(ItemGroup::Swords, 17);
inline constexpr ItemCode ThunderBlade = ItemCodeOf(ItemGroup::Swords, 18);
inline constexpr ItemCode DivineSwordOfArchangel = ItemCodeOf(ItemGroup::Swords, 19);
inline constexpr ItemCode KnightBlade = ItemCodeOf(ItemGroup::Swords, 20);
inline constexpr ItemCode DarkReignBlade = ItemCodeOf(ItemGroup::Swords, 21);
inline constexpr ItemCode BoneBlade = ItemCodeOf(ItemGroup::Swords, 22);
// Item.bmd spells it "Explotion Blade".
inline constexpr ItemCode ExplosionBlade = ItemCodeOf(ItemGroup::Swords, 23);
inline constexpr ItemCode RuneBlade = ItemCodeOf(ItemGroup::Swords, 31);
inline constexpr ItemCode Tomahawk = ItemCodeOf(ItemGroup::Axes, 3);
inline constexpr ItemCode BattleAxe = ItemCodeOf(ItemGroup::Axes, 5);
inline constexpr ItemCode Flaid = ItemCodeOf(ItemGroup::Maces, 2);
inline constexpr ItemCode CrystalMorningStar = ItemCodeOf(ItemGroup::Maces, 4);
inline constexpr ItemCode CrystalSword = ItemCodeOf(ItemGroup::Maces, 5);
inline constexpr ItemCode ChaosDragonAxe = ItemCodeOf(ItemGroup::Maces, 6);
inline constexpr ItemCode BattleScepter = ItemCodeOf(ItemGroup::Maces, 8);
inline constexpr ItemCode MasterScepter = ItemCodeOf(ItemGroup::Maces, 9);
inline constexpr ItemCode GreatScepter = ItemCodeOf(ItemGroup::Maces, 10);
inline constexpr ItemCode LordScepter = ItemCodeOf(ItemGroup::Maces, 11);
inline constexpr ItemCode GreatLordScepter = ItemCodeOf(ItemGroup::Maces, 12);
inline constexpr ItemCode DivineScepterOfArchangel = ItemCodeOf(ItemGroup::Maces, 13);
inline constexpr ItemCode SoleyScepter = ItemCodeOf(ItemGroup::Maces, 14);
inline constexpr ItemCode LightSpear = ItemCodeOf(ItemGroup::Spears, 0);
inline constexpr ItemCode Spear = ItemCodeOf(ItemGroup::Spears, 1);
inline constexpr ItemCode DragonLance = ItemCodeOf(ItemGroup::Spears, 2);
inline constexpr ItemCode SerpentSpear = ItemCodeOf(ItemGroup::Spears, 4);
inline constexpr ItemCode DoublePoleaxe = ItemCodeOf(ItemGroup::Spears, 5);
inline constexpr ItemCode BillOfBalrog = ItemCodeOf(ItemGroup::Spears, 9);
inline constexpr ItemCode DragonSpear = ItemCodeOf(ItemGroup::Spears, 10);
inline constexpr ItemCode ShortBow = ItemCodeOf(ItemGroup::Bows, 0);
inline constexpr ItemCode ElvenBow = ItemCodeOf(ItemGroup::Bows, 2);
inline constexpr ItemCode BattleBow = ItemCodeOf(ItemGroup::Bows, 3);
inline constexpr ItemCode TigerBow = ItemCodeOf(ItemGroup::Bows, 4);
inline constexpr ItemCode SilverBow = ItemCodeOf(ItemGroup::Bows, 5);
inline constexpr ItemCode ChaosNatureBow = ItemCodeOf(ItemGroup::Bows, 6);
inline constexpr ItemCode Bolt = ItemCodeOf(ItemGroup::Bows, 7);
inline constexpr ItemCode Crossbow = ItemCodeOf(ItemGroup::Bows, 8);
inline constexpr ItemCode GoldenCrossbow = ItemCodeOf(ItemGroup::Bows, 9);
inline constexpr ItemCode BlueWingCrossbow = ItemCodeOf(ItemGroup::Bows, 13);
inline constexpr ItemCode AquaGoldCrossbow = ItemCodeOf(ItemGroup::Bows, 14);
inline constexpr ItemCode Arrow = ItemCodeOf(ItemGroup::Bows, 15);
inline constexpr ItemCode SaintCrossbow = ItemCodeOf(ItemGroup::Bows, 16);
inline constexpr ItemCode CelestialBow = ItemCodeOf(ItemGroup::Bows, 17);
inline constexpr ItemCode DivineCrossbowOfArchangel = ItemCodeOf(ItemGroup::Bows, 18);
inline constexpr ItemCode GreatReignCrossbow = ItemCodeOf(ItemGroup::Bows, 19);
inline constexpr ItemCode ArrowViperBow = ItemCodeOf(ItemGroup::Bows, 20);
inline constexpr ItemCode SylphWindBow = ItemCodeOf(ItemGroup::Bows, 21);
inline constexpr ItemCode SkullStaff = ItemCodeOf(ItemGroup::Staffs, 0);
inline constexpr ItemCode GordonStaff = ItemCodeOf(ItemGroup::Staffs, 4);
inline constexpr ItemCode LegendaryStaff = ItemCodeOf(ItemGroup::Staffs, 5);
inline constexpr ItemCode StaffOfRessurection = ItemCodeOf(ItemGroup::Staffs, 6);
inline constexpr ItemCode ChaosLightningStaff = ItemCodeOf(ItemGroup::Staffs, 7);
inline constexpr ItemCode StaffOfDestruction = ItemCodeOf(ItemGroup::Staffs, 8);
inline constexpr ItemCode DragonSoulStaff = ItemCodeOf(ItemGroup::Staffs, 9);
inline constexpr ItemCode DivineStaffOfArchangel = ItemCodeOf(ItemGroup::Staffs, 10);
inline constexpr ItemCode StaffOfKundun = ItemCodeOf(ItemGroup::Staffs, 11);
inline constexpr ItemCode GrandViperStaff = ItemCodeOf(ItemGroup::Staffs, 12);
inline constexpr ItemCode SerpentShield = ItemCodeOf(ItemGroup::Shields, 11);
inline constexpr ItemCode BronzeShield = ItemCodeOf(ItemGroup::Shields, 12);
inline constexpr ItemCode DragonShield = ItemCodeOf(ItemGroup::Shields, 13);
inline constexpr ItemCode LegendaryShield = ItemCodeOf(ItemGroup::Shields, 14);
inline constexpr ItemCode GrandSoulShield = ItemCodeOf(ItemGroup::Shields, 15);
inline constexpr ItemCode ElementalShield = ItemCodeOf(ItemGroup::Shields, 16);
inline constexpr ItemCode BronzeHelm = ItemCodeOf(ItemGroup::Helms, 0);
inline constexpr ItemCode PadHelm = ItemCodeOf(ItemGroup::Helms, 2);
inline constexpr ItemCode PlateHelm = ItemCodeOf(ItemGroup::Helms, 9);
inline constexpr ItemCode VineHelm = ItemCodeOf(ItemGroup::Helms, 10);
inline constexpr ItemCode SilkHelm = ItemCodeOf(ItemGroup::Helms, 11);
inline constexpr ItemCode WindHelm = ItemCodeOf(ItemGroup::Helms, 12);
inline constexpr ItemCode SpiritHelm = ItemCodeOf(ItemGroup::Helms, 13);
inline constexpr ItemCode DivineHelm = ItemCodeOf(ItemGroup::Helms, 19);
inline constexpr ItemCode RedSpiritHelm = ItemCodeOf(ItemGroup::Helms, 24);
inline constexpr ItemCode DragonKnightHelm = ItemCodeOf(ItemGroup::Helms, 29);
inline constexpr ItemCode VenomMistHelm = ItemCodeOf(ItemGroup::Helms, 30);
inline constexpr ItemCode SylpidrayHelm = ItemCodeOf(ItemGroup::Helms, 31);
inline constexpr ItemCode SunlightHelm = ItemCodeOf(ItemGroup::Helms, 33);
inline constexpr ItemCode PadArmor = ItemCodeOf(ItemGroup::Armors, 2);
inline constexpr ItemCode LegendaryArmor = ItemCodeOf(ItemGroup::Armors, 3);
inline constexpr ItemCode BoneArmor = ItemCodeOf(ItemGroup::Armors, 4);
inline constexpr ItemCode ScaleArmor = ItemCodeOf(ItemGroup::Armors, 6);
inline constexpr ItemCode BrassArmor = ItemCodeOf(ItemGroup::Armors, 8);
inline constexpr ItemCode PlateArmor = ItemCodeOf(ItemGroup::Armors, 9);
inline constexpr ItemCode StormCrowArmor = ItemCodeOf(ItemGroup::Armors, 15);
inline constexpr ItemCode ThunderHawkArmor = ItemCodeOf(ItemGroup::Armors, 20);
inline constexpr ItemCode HurricaneArmor = ItemCodeOf(ItemGroup::Armors, 23);
inline constexpr ItemCode DragonKnightArmor = ItemCodeOf(ItemGroup::Armors, 29);
inline constexpr ItemCode VenomMistArmor = ItemCodeOf(ItemGroup::Armors, 30);
inline constexpr ItemCode VolcanoArmor = ItemCodeOf(ItemGroup::Armors, 32);
inline constexpr ItemCode SunlightArmor = ItemCodeOf(ItemGroup::Armors, 33);
inline constexpr ItemCode PlatePants = ItemCodeOf(ItemGroup::Pants, 9);
inline constexpr ItemCode StormCrowPants = ItemCodeOf(ItemGroup::Pants, 15);
inline constexpr ItemCode GrandSoulPants = ItemCodeOf(ItemGroup::Pants, 18);
inline constexpr ItemCode DivinePants = ItemCodeOf(ItemGroup::Pants, 19);
inline constexpr ItemCode ThunderHawkPants = ItemCodeOf(ItemGroup::Pants, 20);
inline constexpr ItemCode DarkSoulPants = ItemCodeOf(ItemGroup::Pants, 22);
inline constexpr ItemCode HurricanePants = ItemCodeOf(ItemGroup::Pants, 23);
inline constexpr ItemCode RedSpiritPants = ItemCodeOf(ItemGroup::Pants, 24);
inline constexpr ItemCode DragonKnightPants = ItemCodeOf(ItemGroup::Pants, 29);
inline constexpr ItemCode SunlightPants = ItemCodeOf(ItemGroup::Pants, 33);
inline constexpr ItemCode PlateGloves = ItemCodeOf(ItemGroup::Gloves, 9);
inline constexpr ItemCode StormCrowGloves = ItemCodeOf(ItemGroup::Gloves, 15);
inline constexpr ItemCode DivineGloves = ItemCodeOf(ItemGroup::Gloves, 19);
inline constexpr ItemCode ThunderHawkGloves = ItemCodeOf(ItemGroup::Gloves, 20);
inline constexpr ItemCode HurricaneGloves = ItemCodeOf(ItemGroup::Gloves, 23);
inline constexpr ItemCode DragonKnightGloves = ItemCodeOf(ItemGroup::Gloves, 29);
inline constexpr ItemCode SunlightGloves = ItemCodeOf(ItemGroup::Gloves, 33);
inline constexpr ItemCode PlateBoots = ItemCodeOf(ItemGroup::Boots, 9);
inline constexpr ItemCode StormCrowBoots = ItemCodeOf(ItemGroup::Boots, 15);
inline constexpr ItemCode DivineBoots = ItemCodeOf(ItemGroup::Boots, 19);
inline constexpr ItemCode ThunderHawkBoots = ItemCodeOf(ItemGroup::Boots, 20);
inline constexpr ItemCode HurricaneBoots = ItemCodeOf(ItemGroup::Boots, 23);
inline constexpr ItemCode DragonKnightBoots = ItemCodeOf(ItemGroup::Boots, 29);
inline constexpr ItemCode SunlightBoots = ItemCodeOf(ItemGroup::Boots, 33);
inline constexpr ItemCode WingsOfElf = ItemCodeOf(ItemGroup::Wings, 0);
inline constexpr ItemCode WingsOfHeaven = ItemCodeOf(ItemGroup::Wings, 1);
inline constexpr ItemCode WingsOfSatan = ItemCodeOf(ItemGroup::Wings, 2);
inline constexpr ItemCode WingsOfSpirit = ItemCodeOf(ItemGroup::Wings, 3);
inline constexpr ItemCode WingsOfSoul = ItemCodeOf(ItemGroup::Wings, 4);
inline constexpr ItemCode WingsOfDragon = ItemCodeOf(ItemGroup::Wings, 5);
inline constexpr ItemCode WingsOfDarkness = ItemCodeOf(ItemGroup::Wings, 6);
inline constexpr ItemCode OrbOfTwistingSlash = ItemCodeOf(ItemGroup::Wings, 7);
inline constexpr ItemCode HealingOrb = ItemCodeOf(ItemGroup::Wings, 8);
inline constexpr ItemCode OrbOfGreaterDefence = ItemCodeOf(ItemGroup::Wings, 9);
inline constexpr ItemCode OrbOfGreaterDamage = ItemCodeOf(ItemGroup::Wings, 10);
inline constexpr ItemCode OrbOfSummoning = ItemCodeOf(ItemGroup::Wings, 11);
inline constexpr ItemCode OrbOfRagefulBlow = ItemCodeOf(ItemGroup::Wings, 12);
inline constexpr ItemCode OrbOfGreaterFortitude = ItemCodeOf(ItemGroup::Wings, 14);
inline constexpr ItemCode JewelOfChaos = ItemCodeOf(ItemGroup::Wings, 15);
inline constexpr ItemCode OrbOfFireSlash = ItemCodeOf(ItemGroup::Wings, 16);
inline constexpr ItemCode OrbOfDeathStab = ItemCodeOf(ItemGroup::Wings, 19);
inline constexpr ItemCode ScrollOfFireBurst = ItemCodeOf(ItemGroup::Wings, 21);
inline constexpr ItemCode ScrollOfSummon = ItemCodeOf(ItemGroup::Wings, 22);
inline constexpr ItemCode ScrollOfCriticalDamage = ItemCodeOf(ItemGroup::Wings, 23);
inline constexpr ItemCode ScrollOfElectricSpark = ItemCodeOf(ItemGroup::Wings, 24);
inline constexpr ItemCode JewelOfBlessPlus1 = ItemCodeOf(ItemGroup::Wings, 30);
inline constexpr ItemCode JewelOfSoulPlus1 = ItemCodeOf(ItemGroup::Wings, 31);
// Item.bmd spells it "Gaurdian Angel".
inline constexpr ItemCode GuardianAngel = ItemCodeOf(ItemGroup::Helpers, 0);
inline constexpr ItemCode Imp = ItemCodeOf(ItemGroup::Helpers, 1);
inline constexpr ItemCode HornOfUnilia = ItemCodeOf(ItemGroup::Helpers, 2);
inline constexpr ItemCode HornOfDinorant = ItemCodeOf(ItemGroup::Helpers, 3);
inline constexpr ItemCode DarkHorse = ItemCodeOf(ItemGroup::Helpers, 4);
inline constexpr ItemCode DarkRaven = ItemCodeOf(ItemGroup::Helpers, 5);
// Item.bmd calls it "Contract(Summon)".
inline constexpr ItemCode ContractSummon = ItemCodeOf(ItemGroup::Helpers, 7);
inline constexpr ItemCode RingOfIce = ItemCodeOf(ItemGroup::Helpers, 8);
inline constexpr ItemCode RingOfPoison = ItemCodeOf(ItemGroup::Helpers, 9);
inline constexpr ItemCode TransformationRing = ItemCodeOf(ItemGroup::Helpers, 10);
// Item.bmd calls it "Order(Guardian/Life Stone)".
inline constexpr ItemCode OrderGuardianLifeStone = ItemCodeOf(ItemGroup::Helpers, 11);
inline constexpr ItemCode PendantOfLightning = ItemCodeOf(ItemGroup::Helpers, 12);
inline constexpr ItemCode PendantOfFire = ItemCodeOf(ItemGroup::Helpers, 13);
inline constexpr ItemCode BlueFeather = ItemCodeOf(ItemGroup::Helpers, 14);
inline constexpr ItemCode Fruit = ItemCodeOf(ItemGroup::Helpers, 15);
inline constexpr ItemCode ScrollOfArchangel = ItemCodeOf(ItemGroup::Helpers, 16);
inline constexpr ItemCode BloodBone = ItemCodeOf(ItemGroup::Helpers, 17);
inline constexpr ItemCode InvisibilityCloak = ItemCodeOf(ItemGroup::Helpers, 18);
inline constexpr ItemCode AbsoluteWeaponOfArchangel = ItemCodeOf(ItemGroup::Helpers, 19);
inline constexpr ItemCode WizardsRing = ItemCodeOf(ItemGroup::Helpers, 20);
inline constexpr ItemCode RingOfFire = ItemCodeOf(ItemGroup::Helpers, 21);
inline constexpr ItemCode RingOfMagic = ItemCodeOf(ItemGroup::Helpers, 24);
// Item.bmd calls it "Ring of Ice", like 13:8.
inline constexpr ItemCode PendantOfIce = ItemCodeOf(ItemGroup::Helpers, 25);
inline constexpr ItemCode PendantOfWater = ItemCodeOf(ItemGroup::Helpers, 27);
inline constexpr ItemCode PendantOfAbility = ItemCodeOf(ItemGroup::Helpers, 28);
inline constexpr ItemCode ArmorOfGuardman = ItemCodeOf(ItemGroup::Helpers, 29);
inline constexpr ItemCode CapeOfLord = ItemCodeOf(ItemGroup::Helpers, 30);
inline constexpr ItemCode Spirit = ItemCodeOf(ItemGroup::Helpers, 31);
// Item.bmd names 13:32 to 13:36 in Chinese (gb2312): "破烂的铠甲" (tattered armor), "女神的祝福" (goddess's blessing),
// "猛兽的脚甲" (beast's foot armor), "角的碎片" (fragment of horn) and "折断的角" (broken horn).
inline constexpr ItemCode SplinterOfArmor = ItemCodeOf(ItemGroup::Helpers, 32);
inline constexpr ItemCode BlessOfGuardian = ItemCodeOf(ItemGroup::Helpers, 33);
inline constexpr ItemCode ClawOfBeast = ItemCodeOf(ItemGroup::Helpers, 34);
inline constexpr ItemCode FragmentOfHorn = ItemCodeOf(ItemGroup::Helpers, 35);
inline constexpr ItemCode BrokenHorn = ItemCodeOf(ItemGroup::Helpers, 36);
inline constexpr ItemCode HornOfDoom = ItemCodeOf(ItemGroup::Helpers, 37);
inline constexpr ItemCode Apple = ItemCodeOf(ItemGroup::Potions, 0);
inline constexpr ItemCode SmallHealingPotion = ItemCodeOf(ItemGroup::Potions, 1);
inline constexpr ItemCode LargeHealingPotion = ItemCodeOf(ItemGroup::Potions, 3);
inline constexpr ItemCode SmallManaPotion = ItemCodeOf(ItemGroup::Potions, 4);
inline constexpr ItemCode LargeManaPotion = ItemCodeOf(ItemGroup::Potions, 6);
inline constexpr ItemCode SiegePotion = ItemCodeOf(ItemGroup::Potions, 7);
inline constexpr ItemCode Antidote = ItemCodeOf(ItemGroup::Potions, 8);
inline constexpr ItemCode Ale = ItemCodeOf(ItemGroup::Potions, 9);
inline constexpr ItemCode TownPortalScroll = ItemCodeOf(ItemGroup::Potions, 10);
inline constexpr ItemCode BoxOfLuck = ItemCodeOf(ItemGroup::Potions, 11);
inline constexpr ItemCode Heart = ItemCodeOf(ItemGroup::Potions, 12);
inline constexpr ItemCode JewelOfBless = ItemCodeOf(ItemGroup::Potions, 13);
inline constexpr ItemCode JewelOfSoul = ItemCodeOf(ItemGroup::Potions, 14);
inline constexpr ItemCode Zen = ItemCodeOf(ItemGroup::Potions, 15);
inline constexpr ItemCode JewelOfLife = ItemCodeOf(ItemGroup::Potions, 16);
inline constexpr ItemCode DevilsEye = ItemCodeOf(ItemGroup::Potions, 17);
inline constexpr ItemCode DevilsKey = ItemCodeOf(ItemGroup::Potions, 18);
inline constexpr ItemCode DevilsInvitation = ItemCodeOf(ItemGroup::Potions, 19);
inline constexpr ItemCode RemedyOfLove = ItemCodeOf(ItemGroup::Potions, 20);
inline constexpr ItemCode Rena = ItemCodeOf(ItemGroup::Potions, 21);
inline constexpr ItemCode JewelOfCreation = ItemCodeOf(ItemGroup::Potions, 22);
inline constexpr ItemCode ScrollOfTheEmperor = ItemCodeOf(ItemGroup::Potions, 23);
inline constexpr ItemCode BrokenSword = ItemCodeOf(ItemGroup::Potions, 24);
inline constexpr ItemCode TearOfElf = ItemCodeOf(ItemGroup::Potions, 25);
inline constexpr ItemCode SoulShardOfWizard = ItemCodeOf(ItemGroup::Potions, 26);
inline constexpr ItemCode LostMap = ItemCodeOf(ItemGroup::Potions, 28);
inline constexpr ItemCode SymbolOfKundun = ItemCodeOf(ItemGroup::Potions, 29);
inline constexpr ItemCode JewelOfGuardian = ItemCodeOf(ItemGroup::Potions, 31);
// Item.bmd spells it "Scroll of Posion".
inline constexpr ItemCode ScrollOfPoison = ItemCodeOf(ItemGroup::Scrolls, 0);
inline constexpr ItemCode ScrollOfTeleport = ItemCodeOf(ItemGroup::Scrolls, 5);
inline constexpr ItemCode ScrollOfTeleportAlly = ItemCodeOf(ItemGroup::Scrolls, 14);
inline constexpr ItemCode ScrollOfSoulBarrier = ItemCodeOf(ItemGroup::Scrolls, 15);
inline constexpr ItemCode ScrollOfDecay = ItemCodeOf(ItemGroup::Scrolls, 16);
} // namespace ItemCodes

// Their models: 0x1c15 is the Rena's code and the Horn of Dinorant's model.
namespace ItemModels
{
inline constexpr ModelSlot Katana = ModelOf(ItemCodes::Katana);
inline constexpr ModelSlot SwordOfAssassin = ModelOf(ItemCodes::SwordOfAssassin);
inline constexpr ModelSlot Blade = ModelOf(ItemCodes::Blade);
inline constexpr ModelSlot Gladius = ModelOf(ItemCodes::Gladius);
inline constexpr ModelSlot Falchion = ModelOf(ItemCodes::Falchion);
inline constexpr ModelSlot SerpentSword = ModelOf(ItemCodes::SerpentSword);
inline constexpr ModelSlot SwordOfSalamander = ModelOf(ItemCodes::SwordOfSalamander);
inline constexpr ModelSlot LightSaber = ModelOf(ItemCodes::LightSaber);
inline constexpr ModelSlot LegendarySword = ModelOf(ItemCodes::LegendarySword);
inline constexpr ModelSlot HeliacalSword = ModelOf(ItemCodes::HeliacalSword);
inline constexpr ModelSlot DoubleBlade = ModelOf(ItemCodes::DoubleBlade);
inline constexpr ModelSlot LightningSword = ModelOf(ItemCodes::LightningSword);
inline constexpr ModelSlot DarkBreaker = ModelOf(ItemCodes::DarkBreaker);
inline constexpr ModelSlot ThunderBlade = ModelOf(ItemCodes::ThunderBlade);
inline constexpr ModelSlot DivineSwordOfArchangel = ModelOf(ItemCodes::DivineSwordOfArchangel);
inline constexpr ModelSlot KnightBlade = ModelOf(ItemCodes::KnightBlade);
inline constexpr ModelSlot DarkReignBlade = ModelOf(ItemCodes::DarkReignBlade);
inline constexpr ModelSlot BoneBlade = ModelOf(ItemCodes::BoneBlade);
inline constexpr ModelSlot ExplosionBlade = ModelOf(ItemCodes::ExplosionBlade);
inline constexpr ModelSlot RuneBlade = ModelOf(ItemCodes::RuneBlade);
inline constexpr ModelSlot Tomahawk = ModelOf(ItemCodes::Tomahawk);
inline constexpr ModelSlot BattleAxe = ModelOf(ItemCodes::BattleAxe);
inline constexpr ModelSlot Flaid = ModelOf(ItemCodes::Flaid);
inline constexpr ModelSlot CrystalMorningStar = ModelOf(ItemCodes::CrystalMorningStar);
inline constexpr ModelSlot CrystalSword = ModelOf(ItemCodes::CrystalSword);
inline constexpr ModelSlot ChaosDragonAxe = ModelOf(ItemCodes::ChaosDragonAxe);
inline constexpr ModelSlot BattleScepter = ModelOf(ItemCodes::BattleScepter);
inline constexpr ModelSlot MasterScepter = ModelOf(ItemCodes::MasterScepter);
inline constexpr ModelSlot GreatScepter = ModelOf(ItemCodes::GreatScepter);
inline constexpr ModelSlot LordScepter = ModelOf(ItemCodes::LordScepter);
inline constexpr ModelSlot GreatLordScepter = ModelOf(ItemCodes::GreatLordScepter);
inline constexpr ModelSlot DivineScepterOfArchangel = ModelOf(ItemCodes::DivineScepterOfArchangel);
inline constexpr ModelSlot SoleyScepter = ModelOf(ItemCodes::SoleyScepter);
inline constexpr ModelSlot LightSpear = ModelOf(ItemCodes::LightSpear);
inline constexpr ModelSlot Spear = ModelOf(ItemCodes::Spear);
inline constexpr ModelSlot DragonLance = ModelOf(ItemCodes::DragonLance);
inline constexpr ModelSlot SerpentSpear = ModelOf(ItemCodes::SerpentSpear);
inline constexpr ModelSlot DoublePoleaxe = ModelOf(ItemCodes::DoublePoleaxe);
inline constexpr ModelSlot BillOfBalrog = ModelOf(ItemCodes::BillOfBalrog);
inline constexpr ModelSlot DragonSpear = ModelOf(ItemCodes::DragonSpear);
inline constexpr ModelSlot ElvenBow = ModelOf(ItemCodes::ElvenBow);
inline constexpr ModelSlot BattleBow = ModelOf(ItemCodes::BattleBow);
inline constexpr ModelSlot TigerBow = ModelOf(ItemCodes::TigerBow);
inline constexpr ModelSlot SilverBow = ModelOf(ItemCodes::SilverBow);
inline constexpr ModelSlot ChaosNatureBow = ModelOf(ItemCodes::ChaosNatureBow);
inline constexpr ModelSlot Bolt = ModelOf(ItemCodes::Bolt);
inline constexpr ModelSlot Crossbow = ModelOf(ItemCodes::Crossbow);
inline constexpr ModelSlot GoldenCrossbow = ModelOf(ItemCodes::GoldenCrossbow);
inline constexpr ModelSlot BlueWingCrossbow = ModelOf(ItemCodes::BlueWingCrossbow);
inline constexpr ModelSlot AquaGoldCrossbow = ModelOf(ItemCodes::AquaGoldCrossbow);
inline constexpr ModelSlot Arrow = ModelOf(ItemCodes::Arrow);
inline constexpr ModelSlot SaintCrossbow = ModelOf(ItemCodes::SaintCrossbow);
inline constexpr ModelSlot CelestialBow = ModelOf(ItemCodes::CelestialBow);
inline constexpr ModelSlot DivineCrossbowOfArchangel = ModelOf(ItemCodes::DivineCrossbowOfArchangel);
inline constexpr ModelSlot GreatReignCrossbow = ModelOf(ItemCodes::GreatReignCrossbow);
inline constexpr ModelSlot ArrowViperBow = ModelOf(ItemCodes::ArrowViperBow);
inline constexpr ModelSlot SylphWindBow = ModelOf(ItemCodes::SylphWindBow);
inline constexpr ModelSlot SkullStaff = ModelOf(ItemCodes::SkullStaff);
inline constexpr ModelSlot GordonStaff = ModelOf(ItemCodes::GordonStaff);
inline constexpr ModelSlot LegendaryStaff = ModelOf(ItemCodes::LegendaryStaff);
inline constexpr ModelSlot StaffOfRessurection = ModelOf(ItemCodes::StaffOfRessurection);
inline constexpr ModelSlot ChaosLightningStaff = ModelOf(ItemCodes::ChaosLightningStaff);
inline constexpr ModelSlot StaffOfDestruction = ModelOf(ItemCodes::StaffOfDestruction);
inline constexpr ModelSlot DragonSoulStaff = ModelOf(ItemCodes::DragonSoulStaff);
inline constexpr ModelSlot DivineStaffOfArchangel = ModelOf(ItemCodes::DivineStaffOfArchangel);
inline constexpr ModelSlot StaffOfKundun = ModelOf(ItemCodes::StaffOfKundun);
inline constexpr ModelSlot GrandViperStaff = ModelOf(ItemCodes::GrandViperStaff);
inline constexpr ModelSlot SerpentShield = ModelOf(ItemCodes::SerpentShield);
inline constexpr ModelSlot BronzeShield = ModelOf(ItemCodes::BronzeShield);
inline constexpr ModelSlot DragonShield = ModelOf(ItemCodes::DragonShield);
inline constexpr ModelSlot LegendaryShield = ModelOf(ItemCodes::LegendaryShield);
inline constexpr ModelSlot GrandSoulShield = ModelOf(ItemCodes::GrandSoulShield);
inline constexpr ModelSlot ElementalShield = ModelOf(ItemCodes::ElementalShield);
inline constexpr ModelSlot BronzeHelm = ModelOf(ItemCodes::BronzeHelm);
inline constexpr ModelSlot PadHelm = ModelOf(ItemCodes::PadHelm);
inline constexpr ModelSlot PlateHelm = ModelOf(ItemCodes::PlateHelm);
inline constexpr ModelSlot VineHelm = ModelOf(ItemCodes::VineHelm);
inline constexpr ModelSlot SilkHelm = ModelOf(ItemCodes::SilkHelm);
inline constexpr ModelSlot WindHelm = ModelOf(ItemCodes::WindHelm);
inline constexpr ModelSlot SpiritHelm = ModelOf(ItemCodes::SpiritHelm);
inline constexpr ModelSlot DivineHelm = ModelOf(ItemCodes::DivineHelm);
inline constexpr ModelSlot RedSpiritHelm = ModelOf(ItemCodes::RedSpiritHelm);
inline constexpr ModelSlot VenomMistHelm = ModelOf(ItemCodes::VenomMistHelm);
inline constexpr ModelSlot SylpidrayHelm = ModelOf(ItemCodes::SylpidrayHelm);
inline constexpr ModelSlot PlateArmor = ModelOf(ItemCodes::PlateArmor);
inline constexpr ModelSlot StormCrowArmor = ModelOf(ItemCodes::StormCrowArmor);
inline constexpr ModelSlot ThunderHawkArmor = ModelOf(ItemCodes::ThunderHawkArmor);
inline constexpr ModelSlot HurricaneArmor = ModelOf(ItemCodes::HurricaneArmor);
inline constexpr ModelSlot DragonKnightArmor = ModelOf(ItemCodes::DragonKnightArmor);
inline constexpr ModelSlot VenomMistArmor = ModelOf(ItemCodes::VenomMistArmor);
inline constexpr ModelSlot VolcanoArmor = ModelOf(ItemCodes::VolcanoArmor);
inline constexpr ModelSlot PlatePants = ModelOf(ItemCodes::PlatePants);
inline constexpr ModelSlot StormCrowPants = ModelOf(ItemCodes::StormCrowPants);
inline constexpr ModelSlot GrandSoulPants = ModelOf(ItemCodes::GrandSoulPants);
inline constexpr ModelSlot DivinePants = ModelOf(ItemCodes::DivinePants);
inline constexpr ModelSlot ThunderHawkPants = ModelOf(ItemCodes::ThunderHawkPants);
inline constexpr ModelSlot DarkSoulPants = ModelOf(ItemCodes::DarkSoulPants);
inline constexpr ModelSlot HurricanePants = ModelOf(ItemCodes::HurricanePants);
inline constexpr ModelSlot RedSpiritPants = ModelOf(ItemCodes::RedSpiritPants);
inline constexpr ModelSlot PlateGloves = ModelOf(ItemCodes::PlateGloves);
inline constexpr ModelSlot StormCrowGloves = ModelOf(ItemCodes::StormCrowGloves);
inline constexpr ModelSlot DivineGloves = ModelOf(ItemCodes::DivineGloves);
inline constexpr ModelSlot ThunderHawkGloves = ModelOf(ItemCodes::ThunderHawkGloves);
inline constexpr ModelSlot HurricaneGloves = ModelOf(ItemCodes::HurricaneGloves);
inline constexpr ModelSlot PlateBoots = ModelOf(ItemCodes::PlateBoots);
inline constexpr ModelSlot StormCrowBoots = ModelOf(ItemCodes::StormCrowBoots);
inline constexpr ModelSlot DivineBoots = ModelOf(ItemCodes::DivineBoots);
inline constexpr ModelSlot ThunderHawkBoots = ModelOf(ItemCodes::ThunderHawkBoots);
inline constexpr ModelSlot HurricaneBoots = ModelOf(ItemCodes::HurricaneBoots);
inline constexpr ModelSlot DragonKnightBoots = ModelOf(ItemCodes::DragonKnightBoots);
inline constexpr ModelSlot SunlightBoots = ModelOf(ItemCodes::SunlightBoots);
inline constexpr ModelSlot WingsOfElf = ModelOf(ItemCodes::WingsOfElf);
inline constexpr ModelSlot WingsOfSatan = ModelOf(ItemCodes::WingsOfSatan);
inline constexpr ModelSlot WingsOfSpirit = ModelOf(ItemCodes::WingsOfSpirit);
inline constexpr ModelSlot WingsOfSoul = ModelOf(ItemCodes::WingsOfSoul);
inline constexpr ModelSlot WingsOfDragon = ModelOf(ItemCodes::WingsOfDragon);
inline constexpr ModelSlot WingsOfDarkness = ModelOf(ItemCodes::WingsOfDarkness);
inline constexpr ModelSlot OrbOfTwistingSlash = ModelOf(ItemCodes::OrbOfTwistingSlash);
inline constexpr ModelSlot HealingOrb = ModelOf(ItemCodes::HealingOrb);
inline constexpr ModelSlot OrbOfGreaterDefence = ModelOf(ItemCodes::OrbOfGreaterDefence);
inline constexpr ModelSlot OrbOfGreaterDamage = ModelOf(ItemCodes::OrbOfGreaterDamage);
inline constexpr ModelSlot OrbOfSummoning = ModelOf(ItemCodes::OrbOfSummoning);
inline constexpr ModelSlot OrbOfRagefulBlow = ModelOf(ItemCodes::OrbOfRagefulBlow);
inline constexpr ModelSlot OrbOfGreaterFortitude = ModelOf(ItemCodes::OrbOfGreaterFortitude);
inline constexpr ModelSlot JewelOfChaos = ModelOf(ItemCodes::JewelOfChaos);
inline constexpr ModelSlot OrbOfFireSlash = ModelOf(ItemCodes::OrbOfFireSlash);
inline constexpr ModelSlot OrbOfDeathStab = ModelOf(ItemCodes::OrbOfDeathStab);
inline constexpr ModelSlot ScrollOfFireBurst = ModelOf(ItemCodes::ScrollOfFireBurst);
inline constexpr ModelSlot ScrollOfSummon = ModelOf(ItemCodes::ScrollOfSummon);
inline constexpr ModelSlot ScrollOfCriticalDamage = ModelOf(ItemCodes::ScrollOfCriticalDamage);
inline constexpr ModelSlot ScrollOfElectricSpark = ModelOf(ItemCodes::ScrollOfElectricSpark);
inline constexpr ModelSlot JewelOfBlessPlus1 = ModelOf(ItemCodes::JewelOfBlessPlus1);
inline constexpr ModelSlot JewelOfSoulPlus1 = ModelOf(ItemCodes::JewelOfSoulPlus1);
inline constexpr ModelSlot GuardianAngel = ModelOf(ItemCodes::GuardianAngel);
inline constexpr ModelSlot Imp = ModelOf(ItemCodes::Imp);
inline constexpr ModelSlot HornOfUnilia = ModelOf(ItemCodes::HornOfUnilia);
inline constexpr ModelSlot HornOfDinorant = ModelOf(ItemCodes::HornOfDinorant);
inline constexpr ModelSlot DarkHorse = ModelOf(ItemCodes::DarkHorse);
inline constexpr ModelSlot DarkRaven = ModelOf(ItemCodes::DarkRaven);
inline constexpr ModelSlot ContractSummon = ModelOf(ItemCodes::ContractSummon);
inline constexpr ModelSlot TransformationRing = ModelOf(ItemCodes::TransformationRing);
inline constexpr ModelSlot OrderGuardianLifeStone = ModelOf(ItemCodes::OrderGuardianLifeStone);
inline constexpr ModelSlot PendantOfLightning = ModelOf(ItemCodes::PendantOfLightning);
inline constexpr ModelSlot BlueFeather = ModelOf(ItemCodes::BlueFeather);
inline constexpr ModelSlot Fruit = ModelOf(ItemCodes::Fruit);
inline constexpr ModelSlot ScrollOfArchangel = ModelOf(ItemCodes::ScrollOfArchangel);
inline constexpr ModelSlot BloodBone = ModelOf(ItemCodes::BloodBone);
inline constexpr ModelSlot InvisibilityCloak = ModelOf(ItemCodes::InvisibilityCloak);
inline constexpr ModelSlot AbsoluteWeaponOfArchangel = ModelOf(ItemCodes::AbsoluteWeaponOfArchangel);
inline constexpr ModelSlot RingOfFire = ModelOf(ItemCodes::RingOfFire);
inline constexpr ModelSlot RingOfMagic = ModelOf(ItemCodes::RingOfMagic);
inline constexpr ModelSlot PendantOfIce = ModelOf(ItemCodes::PendantOfIce);
inline constexpr ModelSlot ArmorOfGuardman = ModelOf(ItemCodes::ArmorOfGuardman);
inline constexpr ModelSlot CapeOfLord = ModelOf(ItemCodes::CapeOfLord);
inline constexpr ModelSlot Spirit = ModelOf(ItemCodes::Spirit);
inline constexpr ModelSlot SplinterOfArmor = ModelOf(ItemCodes::SplinterOfArmor);
inline constexpr ModelSlot BlessOfGuardian = ModelOf(ItemCodes::BlessOfGuardian);
inline constexpr ModelSlot ClawOfBeast = ModelOf(ItemCodes::ClawOfBeast);
inline constexpr ModelSlot FragmentOfHorn = ModelOf(ItemCodes::FragmentOfHorn);
inline constexpr ModelSlot BrokenHorn = ModelOf(ItemCodes::BrokenHorn);
inline constexpr ModelSlot HornOfDoom = ModelOf(ItemCodes::HornOfDoom);
inline constexpr ModelSlot Apple = ModelOf(ItemCodes::Apple);
inline constexpr ModelSlot SmallHealingPotion = ModelOf(ItemCodes::SmallHealingPotion);
inline constexpr ModelSlot LargeManaPotion = ModelOf(ItemCodes::LargeManaPotion);
inline constexpr ModelSlot SiegePotion = ModelOf(ItemCodes::SiegePotion);
inline constexpr ModelSlot BoxOfLuck = ModelOf(ItemCodes::BoxOfLuck);
inline constexpr ModelSlot Heart = ModelOf(ItemCodes::Heart);
inline constexpr ModelSlot JewelOfBless = ModelOf(ItemCodes::JewelOfBless);
inline constexpr ModelSlot JewelOfSoul = ModelOf(ItemCodes::JewelOfSoul);
inline constexpr ModelSlot Zen = ModelOf(ItemCodes::Zen);
inline constexpr ModelSlot JewelOfLife = ModelOf(ItemCodes::JewelOfLife);
inline constexpr ModelSlot DevilsEye = ModelOf(ItemCodes::DevilsEye);
inline constexpr ModelSlot DevilsKey = ModelOf(ItemCodes::DevilsKey);
inline constexpr ModelSlot DevilsInvitation = ModelOf(ItemCodes::DevilsInvitation);
inline constexpr ModelSlot RemedyOfLove = ModelOf(ItemCodes::RemedyOfLove);
inline constexpr ModelSlot Rena = ModelOf(ItemCodes::Rena);
inline constexpr ModelSlot JewelOfCreation = ModelOf(ItemCodes::JewelOfCreation);
inline constexpr ModelSlot ScrollOfTheEmperor = ModelOf(ItemCodes::ScrollOfTheEmperor);
inline constexpr ModelSlot BrokenSword = ModelOf(ItemCodes::BrokenSword);
inline constexpr ModelSlot TearOfElf = ModelOf(ItemCodes::TearOfElf);
inline constexpr ModelSlot SoulShardOfWizard = ModelOf(ItemCodes::SoulShardOfWizard);
inline constexpr ModelSlot LostMap = ModelOf(ItemCodes::LostMap);
inline constexpr ModelSlot SymbolOfKundun = ModelOf(ItemCodes::SymbolOfKundun);
inline constexpr ModelSlot JewelOfGuardian = ModelOf(ItemCodes::JewelOfGuardian);
inline constexpr ModelSlot ScrollOfPoison = ModelOf(ItemCodes::ScrollOfPoison);

// The models past Item.bmd's codes, named by the file each loads (Tables/PlayerModels.cpp, 0x610faa..0x61155f).
inline constexpr ModelSlot Event02{0x223a};
inline constexpr ModelSlot Event03{0x223b};
inline constexpr ModelSlot MagicBox02{0x223e};
inline constexpr ModelSlot MagicBox04{0x223f};
inline constexpr ModelSlot MagicBox05{0x2240};
inline constexpr ModelSlot Beer02{0x2241};
inline constexpr ModelSlot MagicBox06{0x2242};
inline constexpr ModelSlot MagicBox07{0x2243};
inline constexpr ModelSlot MagicBox08{0x2244};
inline constexpr ModelSlot EventBloodCastle03{0x2245};
inline constexpr ModelSlot QuestItem3rd00{0x2246};
inline constexpr ModelSlot QuestItem3rd01{0x2247};
inline constexpr ModelSlot RingOfLordEvent00{0x2248};
inline constexpr ModelSlot MagicRing00{0x2249};
inline constexpr ModelSlot DarkLordSleeve{0x224a};
inline constexpr ModelSlot LifeStoneItem{0x224c};
} // namespace ItemModels

// The bows the left hand shoots with: 0x800..0x806, 0x811, 0x814 and 0x815.
[[nodiscard]] constexpr bool IsBowCode(ItemCode code) noexcept
{
    return (code >= FirstCodeOf(ItemGroup::Bows) && code < ItemCodes::Bolt) || code == ItemCodes::CelestialBow ||
           code == ItemCodes::ArrowViperBow || code == ItemCodes::SylphWindBow;
}

[[nodiscard]] constexpr bool IsBowModel(ModelSlot model) noexcept
{
    return IsBowCode(ItemCodeOfModel(model));
}

// The crossbows the right hand shoots with: 0x808..0x80e, 0x810 and 0x812..0x9ff.
[[nodiscard]] constexpr bool IsCrossbowCode(ItemCode code) noexcept
{
    return (code >= ItemCodes::Crossbow && code < ItemCodes::Arrow) || code == ItemCodes::SaintCrossbow ||
           (code >= ItemCodes::DivineCrossbowOfArchangel && IsCodeIn(ItemGroup::Bows, code));
}

[[nodiscard]] constexpr bool IsCrossbowModel(ModelSlot model) noexcept
{
    return IsCrossbowCode(ItemCodeOfModel(model));
}

// The older checks' crossbows: the group from the Crossbow on but the Arrows, so 0x811 too.
[[nodiscard]] constexpr bool IsCrossbowOrLaterCode(ItemCode code) noexcept
{
    return code >= ItemCodes::Crossbow && code != ItemCodes::Arrow && IsCodeIn(ItemGroup::Bows, code);
}

[[nodiscard]] constexpr bool IsCrossbowOrLaterModel(ModelSlot model) noexcept
{
    return IsCrossbowOrLaterCode(ItemCodeOfModel(model));
}

// The Divine weapons of Archangel: the sword, the crossbow, the staff and the scepter.
[[nodiscard]] constexpr bool IsArchangelWeaponCode(ItemCode code) noexcept
{
    return code == ItemCodes::DivineSwordOfArchangel || code == ItemCodes::DivineCrossbowOfArchangel ||
           code == ItemCodes::DivineStaffOfArchangel || code == ItemCodes::DivineScepterOfArchangel;
}

[[nodiscard]] constexpr bool IsArchangelWeaponModel(ModelSlot model) noexcept
{
    return IsArchangelWeaponCode(ItemCodeOfModel(model));
}

// The Absolute Weapon of Archangel's three forms, by its level: the staff, the sword and the crossbow.
inline constexpr std::array<ModelSlot, 3> AbsoluteWeaponModels{
    ItemModels::DivineStaffOfArchangel, ItemModels::DivineSwordOfArchangel, ItemModels::DivineCrossbowOfArchangel};
} // namespace Client::Tables
