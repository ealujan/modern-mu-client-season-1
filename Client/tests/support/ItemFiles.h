#pragma once

#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Data/Tables/TableChecksum.h"
#include "support/TableFiles.h"

#include <algorithm>
#include <array>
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
    namespace Layout = Tables::ItemRecordLayout;
    std::vector<std::byte> plain(Tables::ItemTableSize);
    for (const ItemShape& shape : shapes)
    {
        const std::size_t base = std::size_t{shape.type} * ItemRecordSize;
        plain[base + Layout::EquipmentSlot] = std::byte{shape.equipSlot};
        plain[base + Layout::Width] = std::byte{shape.width};
        plain[base + Layout::Height] = std::byte{shape.height};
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

// A synthetic Item.bmd whose record `type` is `plain` and every other record 0, already loaded.
inline Tables::ItemTable ItemTableWithRecord(std::size_t type,
                                             const std::array<std::byte, Tables::ItemRecordSize>& plain)
{
    std::vector<std::byte> records(Tables::ItemTableSize);
    std::copy(plain.begin(), plain.end(), records.begin() + static_cast<std::ptrdiff_t>(type * Tables::ItemRecordSize));
    const std::vector<std::byte> encrypted = EncryptRecords(std::move(records), Tables::ItemRecordSize);
    return Tables::ItemTable(std::span<const std::byte>(encrypted));
}
} // namespace Client::Tests
