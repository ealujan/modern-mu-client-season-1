#pragma once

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

// The items, by their Item.bmd names.
namespace ItemCodes
{
inline constexpr std::int16_t DivineSwordOfArchangel = ItemCode(ItemGroup::Swords, 19);
inline constexpr std::int16_t BoneBlade = ItemCode(ItemGroup::Swords, 22);
// Item.bmd spells it "Explotion Blade".
inline constexpr std::int16_t ExplosionBlade = ItemCode(ItemGroup::Swords, 23);
inline constexpr std::int16_t ChaosDragonAxe = ItemCode(ItemGroup::Maces, 6);
inline constexpr std::int16_t BattleScepter = ItemCode(ItemGroup::Maces, 8);
inline constexpr std::int16_t DivineScepterOfArchangel = ItemCode(ItemGroup::Maces, 13);
inline constexpr std::int16_t SoleyScepter = ItemCode(ItemGroup::Maces, 14);
inline constexpr std::int16_t BillOfBalrog = ItemCode(ItemGroup::Spears, 9);
inline constexpr std::int16_t ShortBow = ItemCode(ItemGroup::Bows, 0);
inline constexpr std::int16_t ChaosNatureBow = ItemCode(ItemGroup::Bows, 6);
inline constexpr std::int16_t Bolt = ItemCode(ItemGroup::Bows, 7);
inline constexpr std::int16_t Arrow = ItemCode(ItemGroup::Bows, 15);
inline constexpr std::int16_t CelestialBow = ItemCode(ItemGroup::Bows, 17);
inline constexpr std::int16_t DivineCrossbowOfArchangel = ItemCode(ItemGroup::Bows, 18);
inline constexpr std::int16_t SylphWindBow = ItemCode(ItemGroup::Bows, 21);
inline constexpr std::int16_t ChaosLightningStaff = ItemCode(ItemGroup::Staffs, 7);
inline constexpr std::int16_t DivineStaffOfArchangel = ItemCode(ItemGroup::Staffs, 10);
inline constexpr std::int16_t GrandViperStaff = ItemCode(ItemGroup::Staffs, 12);
inline constexpr std::int16_t DragonKnightHelm = ItemCode(ItemGroup::Helms, 29);
inline constexpr std::int16_t SunlightHelm = ItemCode(ItemGroup::Helms, 33);
inline constexpr std::int16_t DragonKnightArmor = ItemCode(ItemGroup::Armors, 29);
inline constexpr std::int16_t SunlightArmor = ItemCode(ItemGroup::Armors, 33);
inline constexpr std::int16_t DragonKnightPants = ItemCode(ItemGroup::Pants, 29);
inline constexpr std::int16_t SunlightPants = ItemCode(ItemGroup::Pants, 33);
inline constexpr std::int16_t DragonKnightGloves = ItemCode(ItemGroup::Gloves, 29);
inline constexpr std::int16_t SunlightGloves = ItemCode(ItemGroup::Gloves, 33);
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
inline constexpr std::int16_t OrbOfSummoning = ItemCode(ItemGroup::Wings, 11);
inline constexpr std::int16_t OrbOfRagefulBlow = ItemCode(ItemGroup::Wings, 12);
inline constexpr std::int16_t OrbOfGreaterFortitude = ItemCode(ItemGroup::Wings, 14);
inline constexpr std::int16_t JewelOfChaos = ItemCode(ItemGroup::Wings, 15);
inline constexpr std::int16_t OrbOfFireSlash = ItemCode(ItemGroup::Wings, 16);
inline constexpr std::int16_t OrbOfDeathStab = ItemCode(ItemGroup::Wings, 19);
inline constexpr std::int16_t JewelOfBlessPlus1 = ItemCode(ItemGroup::Wings, 30);
inline constexpr std::int16_t JewelOfSoulPlus1 = ItemCode(ItemGroup::Wings, 31);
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
inline constexpr std::int16_t AbsoluteWeaponOfArchangel = ItemCode(ItemGroup::Helpers, 19);
inline constexpr std::int16_t WizardsRing = ItemCode(ItemGroup::Helpers, 20);
inline constexpr std::int16_t RingOfFire = ItemCode(ItemGroup::Helpers, 21);
inline constexpr std::int16_t RingOfMagic = ItemCode(ItemGroup::Helpers, 24);
// Item.bmd calls it "Ring of Ice", like 13:8.
inline constexpr std::int16_t PendantOfIce = ItemCode(ItemGroup::Helpers, 25);
inline constexpr std::int16_t PendantOfWater = ItemCode(ItemGroup::Helpers, 27);
inline constexpr std::int16_t PendantOfAbility = ItemCode(ItemGroup::Helpers, 28);
inline constexpr std::int16_t CapeOfLord = ItemCode(ItemGroup::Helpers, 30);
inline constexpr std::int16_t HornOfDoom = ItemCode(ItemGroup::Helpers, 37);
inline constexpr std::int16_t Apple = ItemCode(ItemGroup::Potions, 0);
inline constexpr std::int16_t SmallHealingPotion = ItemCode(ItemGroup::Potions, 1);
inline constexpr std::int16_t LargeManaPotion = ItemCode(ItemGroup::Potions, 6);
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
inline constexpr std::int16_t JewelOfGuardian = ItemCode(ItemGroup::Potions, 31);
// Item.bmd spells it "Scroll of Posion".
inline constexpr std::int16_t ScrollOfPoison = ItemCode(ItemGroup::Scrolls, 0);
} // namespace ItemCodes

// Their models: 0x1c15 is the Rena's code and the Horn of Dinorant's model.
namespace ItemModels
{
inline constexpr std::int16_t BillOfBalrog = ModelOf(ItemCodes::BillOfBalrog);
inline constexpr std::int16_t Bolt = ModelOf(ItemCodes::Bolt);
inline constexpr std::int16_t Arrow = ModelOf(ItemCodes::Arrow);
inline constexpr std::int16_t WingsOfElf = ModelOf(ItemCodes::WingsOfElf);
inline constexpr std::int16_t WingsOfSpirit = ModelOf(ItemCodes::WingsOfSpirit);
inline constexpr std::int16_t WingsOfDarkness = ModelOf(ItemCodes::WingsOfDarkness);
inline constexpr std::int16_t OrbOfTwistingSlash = ModelOf(ItemCodes::OrbOfTwistingSlash);
inline constexpr std::int16_t OrbOfSummoning = ModelOf(ItemCodes::OrbOfSummoning);
inline constexpr std::int16_t OrbOfRagefulBlow = ModelOf(ItemCodes::OrbOfRagefulBlow);
inline constexpr std::int16_t OrbOfGreaterFortitude = ModelOf(ItemCodes::OrbOfGreaterFortitude);
inline constexpr std::int16_t JewelOfChaos = ModelOf(ItemCodes::JewelOfChaos);
inline constexpr std::int16_t OrbOfFireSlash = ModelOf(ItemCodes::OrbOfFireSlash);
inline constexpr std::int16_t OrbOfDeathStab = ModelOf(ItemCodes::OrbOfDeathStab);
inline constexpr std::int16_t JewelOfBlessPlus1 = ModelOf(ItemCodes::JewelOfBlessPlus1);
inline constexpr std::int16_t JewelOfSoulPlus1 = ModelOf(ItemCodes::JewelOfSoulPlus1);
inline constexpr std::int16_t HornOfUnilia = ModelOf(ItemCodes::HornOfUnilia);
inline constexpr std::int16_t HornOfDinorant = ModelOf(ItemCodes::HornOfDinorant);
inline constexpr std::int16_t DarkHorse = ModelOf(ItemCodes::DarkHorse);
inline constexpr std::int16_t DarkRaven = ModelOf(ItemCodes::DarkRaven);
inline constexpr std::int16_t TransformationRing = ModelOf(ItemCodes::TransformationRing);
inline constexpr std::int16_t AbsoluteWeaponOfArchangel = ModelOf(ItemCodes::AbsoluteWeaponOfArchangel);
inline constexpr std::int16_t CapeOfLord = ModelOf(ItemCodes::CapeOfLord);
inline constexpr std::int16_t HornOfDoom = ModelOf(ItemCodes::HornOfDoom);
inline constexpr std::int16_t Apple = ModelOf(ItemCodes::Apple);
inline constexpr std::int16_t SmallHealingPotion = ModelOf(ItemCodes::SmallHealingPotion);
inline constexpr std::int16_t LargeManaPotion = ModelOf(ItemCodes::LargeManaPotion);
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
inline constexpr std::int16_t TearOfElf = ModelOf(ItemCodes::TearOfElf);
inline constexpr std::int16_t SoulShardOfWizard = ModelOf(ItemCodes::SoulShardOfWizard);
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
} // namespace Client::Tables
