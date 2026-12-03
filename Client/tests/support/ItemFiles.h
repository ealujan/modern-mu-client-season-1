#pragma once

#include "Tables/ItemTable.h"
#include "Data/Tables/TableChecksum.h"
#include "support/TableFiles.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

// Synthetic Item.bmd: empty encrypted records and a valid checksum; it does not derive from the items port.
namespace Client::Tests
{
inline std::vector<std::byte> EmptyItemTableBytes()
{
    auto records = EncryptRecords(std::vector<std::byte>(Tables::ItemTableSize), Tables::ItemRecordSize);
    const auto checksum = Data::Tables::TableChecksum(std::span(records), Data::Tables::ItemChecksumKey,
                                                      Data::Tables::ChecksumParity::XorOddDwords);
    return WithStoredChecksum(std::move(records), checksum);
}

// The equipment slot (+0x22), the width (+0x24) and the height (+0x25) of an Item.bmd type.
struct ItemShape
{
    std::uint16_t type;
    std::uint8_t width;
    std::uint8_t height;
    std::uint8_t equipSlot;
};

// A WORD of a record, in little endian (like the level it asks for, +0x3a).
struct ItemWord
{
    std::uint16_t type;
    std::size_t offset;
    std::uint16_t value;
};

// A synthetic Item.bmd with those shapes, those WORDs and everything else at 0, already loaded.
inline Tables::ItemTable ItemTableOf(const std::vector<ItemShape>& shapes, const std::vector<ItemWord>& words = {})
{
    using Tables::ItemRecordSize;
    constexpr std::size_t EquipSlotOffset = 0x22;
    constexpr std::size_t WidthOffset = 0x24;
    constexpr std::size_t HeightOffset = 0x25;
    std::vector<std::byte> plain(Tables::ItemTableSize);
    for (const ItemShape& shape : shapes)
    {
        const std::size_t base = std::size_t{shape.type} * ItemRecordSize;
        plain[base + EquipSlotOffset] = std::byte{shape.equipSlot};
        plain[base + WidthOffset] = std::byte{shape.width};
        plain[base + HeightOffset] = std::byte{shape.height};
    }
    for (const ItemWord& word : words)
    {
        const std::size_t at = std::size_t{word.type} * ItemRecordSize + word.offset;
        plain[at] = static_cast<std::byte>(word.value & 0xff);
        plain[at + 1] = static_cast<std::byte>(word.value >> 8);
    }
    const std::vector<std::byte> encrypted = EncryptRecords(std::move(plain), ItemRecordSize);
    return Tables::ItemTable(std::span<const std::byte>(encrypted));
}
} // namespace Client::Tests
