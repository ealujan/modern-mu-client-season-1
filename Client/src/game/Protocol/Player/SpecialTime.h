#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"
#include "Protocol/Outgoing.h"

#include <cstdint>

// The time of an item, the 29 (04, "El tiempo de un ítem: 29"): what the GameServer sends after the Ale
// (GCItemUseSpecialTimeSend, 0x474a70), a C3.
namespace Client::Protocol::Player
{
// The 29, C3 06 29 decrypted (0x4d4020, from 0x4e3bb8): the timer at pkt[3] and the time at pkt[4..5], a
// little-endian word (0x4d47ea).
struct ItemSpecialTime
{
    std::uint8_t timer = 0;
    std::uint16_t time = 0;
};

[[nodiscard]] GAME_API Core::Expected<ItemSpecialTime, Network::ProtocolError>
ReadItemSpecialTime(const Network::Packet& packet);

// The report of a 29 that did not arrive encrypted (0x4d404a..0x4d4706): C1 06 F1 03 00 29 with the XOR32 and as a
// C3, without reading the packet.
[[nodiscard]] GAME_API Outgoing WriteClearItemSpecialTimeReport();
} // namespace Client::Protocol::Player
