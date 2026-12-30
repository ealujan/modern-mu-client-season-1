#include "Tables/MendedNames.h"

#include "Data/Tables/RecordTable.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillRecord.h"
#include "Tables/SkillTable.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Client::Tables
{
namespace
{
struct MendedName
{
    std::size_t record = 0;
    std::string_view original;
    std::string_view name;
};

constexpr std::size_t Item(ItemGroup group, std::int32_t index)
{
    return static_cast<std::size_t>(Number(ItemCodeOf(group, index)));
}

constexpr std::array<MendedName, 15> ItemNames{{
    {.record = Item(ItemGroup::Axes, 6), .original = "Nikea Axe\xa2", .name = "Nikea Axe"},
    {.record = Item(ItemGroup::Maces, 7), .original = "\xbe\xab\xc1\xe9\xd6\xae\xe9\xb3", .name = "Elemental Mace"},
    {.record = Item(ItemGroup::Spears, 1), .original = "Spear\xac", .name = "Spear"},
    {.record = Item(ItemGroup::Bows, 17), .original = "Celestial Bow\xec", .name = "Celestial Bow"},
    {.record = Item(ItemGroup::Helms, 27), .original = "Dark Steel Mask\xa9", .name = "Dark Steel Mask"},
    {.record = Item(ItemGroup::Helms, 33), .original = "Sunlight Helm\xa9", .name = "Sunlight Helm"},
    {.record = Item(ItemGroup::Wings, 26), .original = "\xc4\xa7\xc1\xa6\xc5\xf2\xd5\xcd", .name = "Swell Mana"},
    {.record = Item(ItemGroup::Wings, 32), .original = "\xcd\xb8\xc3\xf7", .name = "Invisibility"},
    {.record = Item(ItemGroup::Wings, 33),
     .original = "\xbd\xe2\xb3\xfd\xcd\xb8\xc3\xf7",
     .name = "Cancel Invisibility"},
    {.record = Item(ItemGroup::Wings, 34), .original = "\xbd\xe2\xb3\xfd\xc4\xa7\xb7\xa8", .name = "Cancel Magic"},
    {.record = Item(ItemGroup::Helpers, 32),
     .original = "\xc6\xc6\xc0\xc3\xb5\xc4\xee\xf8\xbc\xd7",
     .name = "Splinter of Armor"},
    {.record = Item(ItemGroup::Helpers, 33),
     .original = "\xc5\xae\xc9\xf1\xb5\xc4\xd7\xa3\xb8\xa3",
     .name = "Bless of Guardian"},
    {.record = Item(ItemGroup::Helpers, 34),
     .original = "\xc3\xcd\xca\xde\xb5\xc4\xbd\xc5\xbc\xd7",
     .name = "Claw of Beast"},
    {.record = Item(ItemGroup::Helpers, 35), .original = "\xbd\xc7\xb5\xc4\xcb\xe9\xc6\xac", .name = "Piece of Horn"},
    {.record = Item(ItemGroup::Helpers, 36), .original = "\xd5\xdb\xb6\xcf\xb5\xc4\xbd\xc7", .name = "Broken Horn"},
}};

constexpr std::array<MendedName, 6> SkillNames{{
    {.record = 67, .original = "\xbd\xba\xc5\xcf", .name = "Stun"},
    {.record = 68, .original = "\xbd\xba\xc5\xcf\xc7\xd8\xc1\xa6", .name = "Cancel Stun"},
    {.record = 69, .original = "\xbd\xba\xc0\xa3\xb8\xb6\xb3\xaa", .name = "Swell Mana"},
    {.record = 70, .original = "\xc5\xf5\xb8\xed", .name = "Invisibility"},
    {.record = 71, .original = "\xc5\xf5\xb8\xed\xc7\xd8\xc1\xa6", .name = "Cancel Invisibility"},
    {.record = 72, .original = "\xb8\xb6\xb9\xfd\xc7\xd8\xc1\xa6", .name = "Cancel Magic"},
}};

// The record starts with its name, of `NameSize` bytes and read up to its first zero.
template <std::size_t NameSize, std::size_t RecordSize>
void Mend(Data::Tables::RecordTable<RecordSize>& table, std::span<const MendedName> names)
{
    static_assert(NameSize <= RecordSize);
    for (const MendedName& mended : names)
    {
        const auto record = table.Record(mended.record);
        if (!record)
            continue;
        std::array<std::byte, NameSize> original{};
        std::ranges::copy(std::as_bytes(std::span(mended.original)), original.begin());
        const std::size_t withItsZero = mended.original.size() + 1;
        if (!std::ranges::equal(record->first(withItsZero), std::span(original).first(withItsZero)))
            continue;
        std::array<std::byte, NameSize> name{};
        std::ranges::copy(std::as_bytes(std::span(mended.name)), name.begin());
        table.WriteOverTheStart(mended.record, name);
    }
}
} // namespace

void MendTheNames(ItemTable& items)
{
    Mend<ItemRecordLayout::NameSize>(items, ItemNames);
}

void MendTheNames(SkillTable& skills)
{
    Mend<SkillRecordLayout::NameSize>(skills, SkillNames);
}
} // namespace Client::Tables
