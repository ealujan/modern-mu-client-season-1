#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Network/ProtocolError.h"

#include <array>
#include <cstdint>

// The GameServer's hello (F1 00), the first packet after connecting (04-protocolo.md, "El flujo de conexión"; CL2.5).
namespace Client::Protocol::Session
{
// The hello result that accepts the connection: with another, 0x4c1e20 shows "Connectting error".
inline constexpr std::uint8_t HelloAccepted = 1;

struct ServerHello
{
    std::uint8_t result;                   // HelloAccepted, or an error
    std::uint16_t playerIndex;             // the player's index in the GameServer
    std::array<char, VersionSize> version; // the GameServer's, compared with ClientVersion
};

// F1 00: C1 0C F1 00, the result, the index in two big-endian bytes (0x4c1e20 builds it as pkt[5] * 0x100 + pkt[6]) and
// the version, 5 bytes without \0. The caller compares it with ClientVersion (CL4): the original does even when the
// result is not HelloAccepted.
[[nodiscard]] GAME_API Core::Expected<ServerHello, Network::ProtocolError>
ReadServerHello(const Network::Packet& packet);
} // namespace Client::Protocol::Session
