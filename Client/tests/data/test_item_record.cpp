#include "Tables/ItemRecord.h"

#include "Tables/ItemCode.h"
#include "Tables/ItemTable.h"
#include "support/ItemFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace
{
using Client::Tables::ItemClassColumn;
using Client::Tables::ItemCount;
using Client::Tables::ItemRecord;
using Client::Tables::ItemRecordAt;
using Client::Tables::ItemRecordSize;
using Client::Tests::ItemTableWithRecord;
namespace Layout = Client::Tables::ItemRecordLayout;

constexpr auto SomeType = static_cast<std::size_t>(Client::Tables::ItemCodeOf(Client::Tables::ItemGroup::Wings, 16));

// Every byte of the record holds its own offset.
std::array<std::byte, ItemRecordSize> EachByteItsOffset()
{
    std::array<std::byte, ItemRecordSize> plain{};
    for (std::size_t offset = 0; offset < plain.size(); ++offset)
        plain[offset] = static_cast<std::byte>(offset);
    return plain;
}

std::uint8_t ByteAt(std::size_t offset)
{
    return static_cast<std::uint8_t>(offset);
}

std::uint16_t WordAt(std::size_t offset)
{
    return static_cast<std::uint16_t>(offset | (offset + 1) << 8);
}

TEST(ItemRecordTest, ReadsEveryFieldAtItsOffset)
{
    const auto table = ItemTableWithRecord(SomeType, EachByteItsOffset());

    const std::optional<ItemRecord> found = ItemRecordAt(table, SomeType);

    ASSERT_TRUE(found.has_value());
    const ItemRecord& record = *found;
    EXPECT_EQ(record.Bytes().front(), std::byte{ByteAt(Layout::Name)});
    EXPECT_EQ(record.Bytes().back(), std::byte{ByteAt(ItemRecordSize - 1)});
    EXPECT_EQ(record.TwoHanded(), ByteAt(Layout::TwoHanded));
    EXPECT_EQ(record.Level(), WordAt(Layout::Level));
    EXPECT_EQ(record.EquipmentSlot(), ByteAt(Layout::EquipmentSlot));
    EXPECT_EQ(record.Skill(), ByteAt(Layout::Skill));
    EXPECT_EQ(record.Width(), ByteAt(Layout::Width));
    EXPECT_EQ(record.Height(), ByteAt(Layout::Height));
    EXPECT_EQ(record.DamageMin(), ByteAt(Layout::DamageMin));
    EXPECT_EQ(record.DamageMax(), ByteAt(Layout::DamageMax));
    EXPECT_EQ(record.DefenseRate(), ByteAt(Layout::DefenseRate));
    EXPECT_EQ(record.Defense(), ByteAt(Layout::Defense));
    EXPECT_EQ(record.MagicDefense(), ByteAt(Layout::MagicDefense));
    EXPECT_EQ(record.AttackSpeed(), ByteAt(Layout::AttackSpeed));
    EXPECT_EQ(record.WalkSpeed(), ByteAt(Layout::WalkSpeed));
    EXPECT_EQ(record.Durability(), ByteAt(Layout::Durability));
    EXPECT_EQ(record.StaffDurability(), ByteAt(Layout::StaffDurability));
    EXPECT_EQ(record.MagicPower(), ByteAt(Layout::MagicPower));
    EXPECT_EQ(record.RequiredStrength(), WordAt(Layout::RequiredStrength));
    EXPECT_EQ(record.RequiredAgility(), WordAt(Layout::RequiredAgility));
    EXPECT_EQ(record.RequiredEnergy(), WordAt(Layout::RequiredEnergy));
    EXPECT_EQ(record.RequiredVitality(), WordAt(Layout::RequiredVitality));
    EXPECT_EQ(record.RequiredLeadership(), WordAt(Layout::RequiredLeadership));
    EXPECT_EQ(record.RequiredLevel(), WordAt(Layout::RequiredLevel));
    EXPECT_EQ(record.PriceValue(), ByteAt(Layout::PriceValue));
    const auto priceHigh = static_cast<std::uint32_t>(WordAt(Layout::FixedPrice + 2));
    EXPECT_EQ(record.FixedPrice(), static_cast<std::int32_t>(WordAt(Layout::FixedPrice) | priceHigh << 16));
    EXPECT_EQ(record.SetStatKind(), ByteAt(Layout::SetStatKind));
    EXPECT_EQ(record.ClassRequirement(ItemClassColumn::DarkWizard), ByteAt(Layout::Classes));
    EXPECT_EQ(record.ClassRequirement(ItemClassColumn::DarkKnight), ByteAt(Layout::Classes + 1));
    EXPECT_EQ(record.ClassRequirement(ItemClassColumn::Elf), ByteAt(Layout::Classes + 2));
    EXPECT_EQ(record.ClassRequirement(ItemClassColumn::MagicGladiator), ByteAt(Layout::Classes + 3));
    EXPECT_EQ(record.ClassRequirement(ItemClassColumn::DarkLord), ByteAt(Layout::Classes + 4));
    const auto resistances = record.Resistances();
    for (std::size_t index = 0; index < resistances.size(); ++index)
        EXPECT_EQ(resistances[index], ByteAt(Layout::Resistances + index)) << index;
}

TEST(ItemRecordTest, TheFixedPriceKeepsItsSign)
{
    std::array<std::byte, ItemRecordSize> plain{};
    for (std::size_t offset = Layout::FixedPrice; offset < Layout::SetStatKind; ++offset)
        plain[offset] = std::byte{0xff};
    const auto table = ItemTableWithRecord(SomeType, plain);

    const std::optional<ItemRecord> record = ItemRecordAt(table, SomeType);

    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->FixedPrice(), -1);
}

TEST(ItemRecordTest, ATypeOutsideTheTableHasNoRecord)
{
    const auto table = ItemTableWithRecord(SomeType, EachByteItsOffset());

    EXPECT_FALSE(ItemRecordAt(table, ItemCount).has_value());
    EXPECT_TRUE(ItemRecordAt(table, ItemCount - 1).has_value());
}
} // namespace
