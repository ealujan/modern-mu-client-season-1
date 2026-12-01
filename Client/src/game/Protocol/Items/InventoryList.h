#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// The inventory, F3 10 (04, "El F3 10, el inventario").
namespace Client::Protocol::Items
{
inline constexpr std::size_t InventoryItemDataSize = 7;
inline constexpr std::size_t InventoryEntrySize = InventoryItemDataSize + sizeof(std::uint8_t);

struct InventoryEntry
{
    std::uint8_t slot = 0;
    std::array<std::byte, InventoryItemDataSize> item{};
};

struct InventoryList
{
    std::vector<InventoryEntry> items;
};

// 0x5bc75d: with this type 0x5bc740 returns without touching anything.
inline constexpr std::uint16_t NoInventoryItem = 0x1fff;

// 0x54b3a0: byte 0, bit 0x80 of byte 3 as bit 8 and the upper four of byte 5 as bits 9 to 12. Bytes 1, 2, 4 and 6
// and the lower four of byte 5 do not count.
[[nodiscard]] GAME_API std::uint16_t InventoryItemType(std::span<const std::byte, InventoryItemDataSize> bytes);

// The C2 MuRet's transport rebuilds from the C4, whatever WasDecrypted says. The list keeps the packet's order, its
// duplicates and any slot, and ignores what follows the counted entries. TooShort without the count or a whole entry,
// with no partial result (ADR 0010). Only the wire: 0x4c55a0's initialization, its admission flag and the placing are
// Items::ApplyInventory's and Items::PlaceInventoryItem's (06, "El F3 10, el inventario").
[[nodiscard]] GAME_API Core::Expected<InventoryList, Network::ProtocolError>
ReadInventoryList(const Network::Packet& packet);
} // namespace Client::Protocol::Items
