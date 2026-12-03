#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include <cstdint>
#include <string>
#include <vector>

// The ConnectServer's server list: asking for it (F4 02), reading it (F4 06), choosing one (F4 03) and reading where to
// connect (the F4 03 reply) (04-protocolo.md, "El flujo de conexión"; CL2.5). What goes to the ConnectServer is in
// clear, without the XOR32: 0x4c6070 builds the request without the send engine, and the F4 03 reaches the wire with
// its 03 untouched. What is read is what FoxAnti's layer leaves (CL2.4): the list reaches the wire as F4 02 and FoxAnti
// turns it into F4 06, and the chosen code goes back through it to be translated.
namespace Client::Protocol::Session
{
// F4 02: C1 04 F4 02, in clear.
[[nodiscard]] GAME_API Outgoing WriteServerListRequest();

// C1 04 F4 06, in clear, without rand(): the login's credits button (0x641203) and its close (0x63f9a0) build it. What
// the CS answers is unread (08, P-C78).
[[nodiscard]] GAME_API Outgoing WriteCreditsNotice();

// An entry of the list.
struct ServerEntry
{
    std::uint16_t code; // the one chosen with F4 03; with FoxAnti, the ConnectServer's plus its delta
    std::uint8_t load;  // the server's load
};

// F4 06: C2, the count in two big-endian bytes (0x4c1860 builds it as pkt[5] * 0x100 + pkt[6]) and a 4-byte entry per
// server: the code (u16 little-endian), the load and an unread byte. TooShort if the count names more entries than fit
// in the packet; whatever follows the last is not read.
[[nodiscard]] GAME_API Core::Expected<std::vector<ServerEntry>, Network::ProtocolError>
ReadServerList(const Network::Packet& packet);

// F4 03: C1 06 F4 03 and the code, u16 little-endian, in clear. main.exe sends the list's (400 for the lab's 0) and
// FoxAnti turns it back into the ConnectServer's.
[[nodiscard]] GAME_API Outgoing WriteServerSelect(std::uint16_t code);

// Where to connect: the chosen GameServer.
struct ServerAddress
{
    std::string host;
    std::uint16_t port;
};

// The F4 03 reply: C1 16 F4 03, the host in 16 bytes and the port, u16 little-endian. The host's first 15 bytes are
// read, like the original (0x4e3341), up to the first \0, or all 15 without one: byte 16 is never read.
[[nodiscard]] GAME_API Core::Expected<ServerAddress, Network::ProtocolError>
ReadServerAddress(const Network::Packet& packet);
} // namespace Client::Protocol::Session
