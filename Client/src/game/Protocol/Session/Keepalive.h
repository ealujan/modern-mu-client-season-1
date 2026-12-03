#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"
#include "Protocol/Outgoing.h"

#include <cstdint>

// The keepalive (0E) the client sends the GameServer on entering and then every 20 seconds (04-protocolo.md, "El flujo
// de conexión"; CL2.5). It carries the client's tick and the WORDs at character+0x4C and +0x58, the attack and magic
// speeds: the original GameServer reads them at +8 and +10 and compares them with its own (0x415291 and 0x4152ac, the
// server research's CGLiveClient), logging "edited attack speed" (0x41532b) if they fail; whether it compares with !=
// or a signed or unsigned < is not settled. The repack's GS has that comparison disabled: 0x41529b and 0x4152b6 always
// jump to the else (repack_patches.tsv). Before sending them the original subtracts 20 or 25 by two bits of the
// character (0x4bee60 and 0x4af4e0's WM_TIMER).
namespace Client::Protocol::Session
{
// The bits of character+0x3C that change the keepalive's speeds; the research has not named them yet.
inline constexpr std::uint8_t KeepaliveAdjust20 = 0x01; // subtracts 20; wins if both are set
inline constexpr std::uint8_t KeepaliveAdjust25 = 0x08; // resta 25

// The speed the keepalive carries: minus 20 with KeepaliveAdjust20 in `characterFlags`, else minus 25 with
// KeepaliveAdjust25, else as is. It wraps in 16 bits: 3 minus 25 is 0xFFEA.
[[nodiscard]] GAME_API std::uint16_t KeepaliveSpeed(std::uint16_t speed, std::uint8_t characterFlags);

struct Keepalive
{
    std::uint32_t tick;        // the client's GetTickCount
    std::uint16_t attackSpeed; // already through KeepaliveSpeed
    std::uint16_t magicSpeed;  // already through KeepaliveSpeed
};

// 0E: C1 0C 0E 00, the tick (u32 little-endian) and the two speeds (u16 little-endian); with the XOR32, to encrypt. The
// 00 aligns the tick to 4 bytes in the GameServer's struct.
[[nodiscard]] GAME_API Outgoing WriteKeepalive(const Keepalive& keepalive);

// The GameServer's 71 (0x4e465b): C1 03 71, of which nothing past the opcode is read.
struct Ping
{
};
[[nodiscard]] GAME_API Core::Expected<Ping, Network::ProtocolError> ReadPing(const Network::Packet& packet);

// 0x4d5910's answer: the same C1 03 71, in clear and without the XOR32, straight to send().
[[nodiscard]] GAME_API Outgoing WritePingReply();
} // namespace Client::Protocol::Session
