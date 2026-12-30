#pragma once

#include "Core/TextCodec.h"
#include "Tables/ItemTable.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// An Item.bmd record (0x54b9e0) read through the names of its fields. Words and the price are little endian.
namespace Client::Tables
{
namespace ItemRecordLayout
{
inline constexpr std::size_t Name = 0x00;
inline constexpr std::size_t NameSize = 30;
inline constexpr std::size_t TwoHanded = 0x1e;
inline constexpr std::size_t Level = 0x20;
inline constexpr std::size_t EquipmentSlot = 0x22;
inline constexpr std::size_t Skill = 0x23;
inline constexpr std::size_t Width = 0x24;
inline constexpr std::size_t Height = 0x25;
inline constexpr std::size_t DamageMin = 0x26;
inline constexpr std::size_t DamageMax = 0x27;
inline constexpr std::size_t DefenseRate = 0x28;
inline constexpr std::size_t Defense = 0x29;
inline constexpr std::size_t MagicDefense = 0x2a;
inline constexpr std::size_t AttackSpeed = 0x2b;
inline constexpr std::size_t WalkSpeed = 0x2c;
inline constexpr std::size_t Durability = 0x2d;
inline constexpr std::size_t StaffDurability = 0x2e;
inline constexpr std::size_t MagicPower = 0x2f;
inline constexpr std::size_t RequiredStrength = 0x30;
inline constexpr std::size_t RequiredAgility = 0x32;
inline constexpr std::size_t RequiredEnergy = 0x34;
inline constexpr std::size_t RequiredVitality = 0x36;
inline constexpr std::size_t RequiredLeadership = 0x38;
inline constexpr std::size_t RequiredLevel = 0x3a;
inline constexpr std::size_t PriceValue = 0x3c;
inline constexpr std::size_t FixedPrice = 0x40;
inline constexpr std::size_t SetStatKind = 0x44;
inline constexpr std::size_t Classes = 0x45;
inline constexpr std::size_t ClassCount = 5;
inline constexpr std::size_t Resistances = 0x4a;
inline constexpr std::size_t ResistanceCount = 7;
static_assert(Resistances + ResistanceCount <= ItemRecordSize);
} // namespace ItemRecordLayout

// The columns of +0x45..+0x49, in 0x5af590's order.
enum class ItemClassColumn : std::uint8_t
{
    DarkWizard,
    DarkKnight,
    Elf,
    MagicGladiator,
    DarkLord,
};

// Points into its table: valid while the table lives.
class ItemRecord
{
public:
    explicit ItemRecord(std::span<const std::byte, ItemRecordSize> bytes,
                        Core::TextEncoding nameEncoding = Core::TextEncoding::Windows1252) noexcept
        : m_bytes(bytes), m_nameEncoding(nameEncoding)
    {
    }

    [[nodiscard]] Core::TextEncoding NameEncoding() const noexcept
    {
        return m_nameEncoding;
    }

    // The whole record: the name is read up to its first '\0', which may lie past its 30 bytes (the original's "%s").
    [[nodiscard]] std::span<const std::byte, ItemRecordSize> Bytes() const noexcept
    {
        return m_bytes;
    }
    [[nodiscard]] std::uint8_t TwoHanded() const noexcept
    {
        return Byte(ItemRecordLayout::TwoHanded);
    }
    [[nodiscard]] std::uint16_t Level() const noexcept
    {
        return Word(ItemRecordLayout::Level);
    }
    [[nodiscard]] std::uint8_t EquipmentSlot() const noexcept
    {
        return Byte(ItemRecordLayout::EquipmentSlot);
    }
    [[nodiscard]] std::uint8_t Skill() const noexcept
    {
        return Byte(ItemRecordLayout::Skill);
    }
    [[nodiscard]] std::uint8_t Width() const noexcept
    {
        return Byte(ItemRecordLayout::Width);
    }
    [[nodiscard]] std::uint8_t Height() const noexcept
    {
        return Byte(ItemRecordLayout::Height);
    }
    [[nodiscard]] std::uint8_t DamageMin() const noexcept
    {
        return Byte(ItemRecordLayout::DamageMin);
    }
    [[nodiscard]] std::uint8_t DamageMax() const noexcept
    {
        return Byte(ItemRecordLayout::DamageMax);
    }
    [[nodiscard]] std::uint8_t DefenseRate() const noexcept
    {
        return Byte(ItemRecordLayout::DefenseRate);
    }
    [[nodiscard]] std::uint8_t Defense() const noexcept
    {
        return Byte(ItemRecordLayout::Defense);
    }
    [[nodiscard]] std::uint8_t MagicDefense() const noexcept
    {
        return Byte(ItemRecordLayout::MagicDefense);
    }
    [[nodiscard]] std::uint8_t AttackSpeed() const noexcept
    {
        return Byte(ItemRecordLayout::AttackSpeed);
    }
    [[nodiscard]] std::uint8_t WalkSpeed() const noexcept
    {
        return Byte(ItemRecordLayout::WalkSpeed);
    }
    [[nodiscard]] std::uint8_t Durability() const noexcept
    {
        return Byte(ItemRecordLayout::Durability);
    }
    [[nodiscard]] std::uint8_t StaffDurability() const noexcept
    {
        return Byte(ItemRecordLayout::StaffDurability);
    }
    [[nodiscard]] std::uint8_t MagicPower() const noexcept
    {
        return Byte(ItemRecordLayout::MagicPower);
    }
    [[nodiscard]] std::uint16_t RequiredStrength() const noexcept
    {
        return Word(ItemRecordLayout::RequiredStrength);
    }
    [[nodiscard]] std::uint16_t RequiredAgility() const noexcept
    {
        return Word(ItemRecordLayout::RequiredAgility);
    }
    [[nodiscard]] std::uint16_t RequiredEnergy() const noexcept
    {
        return Word(ItemRecordLayout::RequiredEnergy);
    }
    [[nodiscard]] std::uint16_t RequiredVitality() const noexcept
    {
        return Word(ItemRecordLayout::RequiredVitality);
    }
    [[nodiscard]] std::uint16_t RequiredLeadership() const noexcept
    {
        return Word(ItemRecordLayout::RequiredLeadership);
    }
    [[nodiscard]] std::uint16_t RequiredLevel() const noexcept
    {
        return Word(ItemRecordLayout::RequiredLevel);
    }
    [[nodiscard]] std::uint8_t PriceValue() const noexcept
    {
        return Byte(ItemRecordLayout::PriceValue);
    }
    // Signed, as 0x54d0f0 reads it (CDQ, JL).
    [[nodiscard]] std::int32_t FixedPrice() const noexcept
    {
        const auto low = static_cast<std::uint32_t>(Word(ItemRecordLayout::FixedPrice));
        const auto high = static_cast<std::uint32_t>(Word(ItemRecordLayout::FixedPrice + 2));
        return static_cast<std::int32_t>(low | (high << 16));
    }
    [[nodiscard]] std::uint8_t SetStatKind() const noexcept
    {
        return Byte(ItemRecordLayout::SetStatKind);
    }
    [[nodiscard]] std::uint8_t ClassRequirement(ItemClassColumn column) const noexcept
    {
        return Byte(ItemRecordLayout::Classes + static_cast<std::size_t>(column));
    }
    [[nodiscard]] std::array<std::uint8_t, ItemRecordLayout::ResistanceCount> Resistances() const noexcept
    {
        std::array<std::uint8_t, ItemRecordLayout::ResistanceCount> resistances{};
        for (std::size_t index = 0; index < resistances.size(); ++index)
        {
            resistances[index] = Byte(ItemRecordLayout::Resistances + index);
        }
        return resistances;
    }

private:
    [[nodiscard]] std::uint8_t Byte(std::size_t offset) const noexcept
    {
        return std::to_integer<std::uint8_t>(m_bytes[offset]);
    }
    [[nodiscard]] std::uint16_t Word(std::size_t offset) const noexcept
    {
        return static_cast<std::uint16_t>(Byte(offset) | (Byte(offset + 1) << 8));
    }

    std::span<const std::byte, ItemRecordSize> m_bytes;
    Core::TextEncoding m_nameEncoding;
};

// The record of item `type` (section * 512 + index); outside the table, std::nullopt.
[[nodiscard]] inline std::optional<ItemRecord> ItemRecordAt(const ItemTable& table, std::size_t type) noexcept
{
    const auto bytes = table.Record(type);
    if (!bytes)
    {
        return std::nullopt;
    }
    return ItemRecord(*bytes, table.NameEncoding());
}
// On a temporary table it does not compile: the record would dangle.
std::optional<ItemRecord> ItemRecordAt(const ItemTable&& table, std::size_t type) = delete;
} // namespace Client::Tables
