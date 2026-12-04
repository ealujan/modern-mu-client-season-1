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

[[nodiscard]] constexpr std::int16_t FirstModelOf(ItemGroup group) noexcept
{
    return ModelOf(FirstCodeOf(group));
}

// The items several files name, by their Item.bmd names.
namespace ItemCodes
{
inline constexpr std::int16_t WingsOfDarkness = ItemCode(ItemGroup::Wings, 6);
inline constexpr std::int16_t HornOfUnilia = ItemCode(ItemGroup::Helpers, 2);
inline constexpr std::int16_t HornOfDinorant = ItemCode(ItemGroup::Helpers, 3);
inline constexpr std::int16_t DarkHorse = ItemCode(ItemGroup::Helpers, 4);
inline constexpr std::int16_t DarkRaven = ItemCode(ItemGroup::Helpers, 5);
inline constexpr std::int16_t AbsoluteWeaponOfArchangel = ItemCode(ItemGroup::Helpers, 19);
inline constexpr std::int16_t CapeOfLord = ItemCode(ItemGroup::Helpers, 30);
inline constexpr std::int16_t HornOfDoom = ItemCode(ItemGroup::Helpers, 37);
inline constexpr std::int16_t Heart = ItemCode(ItemGroup::Potions, 12);
inline constexpr std::int16_t Zen = ItemCode(ItemGroup::Potions, 15);
inline constexpr std::int16_t RemedyOfLove = ItemCode(ItemGroup::Potions, 20);
inline constexpr std::int16_t Rena = ItemCode(ItemGroup::Potions, 21);
inline constexpr std::int16_t JewelOfCreation = ItemCode(ItemGroup::Potions, 22);
inline constexpr std::int16_t ScrollOfTheEmperor = ItemCode(ItemGroup::Potions, 23);
} // namespace ItemCodes

// Their models: 0x1c15 is the Rena's code and the Horn of Dinorant's model.
namespace ItemModels
{
inline constexpr std::int16_t WingsOfDarkness = ModelOf(ItemCodes::WingsOfDarkness);
inline constexpr std::int16_t HornOfUnilia = ModelOf(ItemCodes::HornOfUnilia);
inline constexpr std::int16_t HornOfDinorant = ModelOf(ItemCodes::HornOfDinorant);
inline constexpr std::int16_t DarkHorse = ModelOf(ItemCodes::DarkHorse);
inline constexpr std::int16_t DarkRaven = ModelOf(ItemCodes::DarkRaven);
inline constexpr std::int16_t AbsoluteWeaponOfArchangel = ModelOf(ItemCodes::AbsoluteWeaponOfArchangel);
inline constexpr std::int16_t CapeOfLord = ModelOf(ItemCodes::CapeOfLord);
inline constexpr std::int16_t HornOfDoom = ModelOf(ItemCodes::HornOfDoom);
inline constexpr std::int16_t Heart = ModelOf(ItemCodes::Heart);
inline constexpr std::int16_t Zen = ModelOf(ItemCodes::Zen);
inline constexpr std::int16_t RemedyOfLove = ModelOf(ItemCodes::RemedyOfLove);
inline constexpr std::int16_t Rena = ModelOf(ItemCodes::Rena);
inline constexpr std::int16_t JewelOfCreation = ModelOf(ItemCodes::JewelOfCreation);
inline constexpr std::int16_t ScrollOfTheEmperor = ModelOf(ItemCodes::ScrollOfTheEmperor);
} // namespace ItemModels
} // namespace Client::Tables
