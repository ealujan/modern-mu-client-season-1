#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include <cstdint>

// The poison's damage, F3 07 (0x4e30e2 in the F3 sub-dispatcher): the damage at pkt[4..5], high byte first
// (0x4e30e6..0x4e30f7). The GameServer sends it every 3 seconds while the character is poisoned.
namespace Client::Protocol::Player
{
struct PoisonDamage
{
    std::uint16_t damage = 0;
};

[[nodiscard]] GAME_API Core::Expected<PoisonDamage, Network::ProtocolError>
ReadPoisonDamage(const Network::Packet& packet);
} // namespace Client::Protocol::Player
