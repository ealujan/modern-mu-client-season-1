#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Session/ClientBuild.h"
#include "Network/ProtocolError.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// The map server change (CL9 milestone 13; 04 § «Castle Siege, la batalla»): the B1 00 with which the GameServer sends
// the client to another (0x4e5056 calls 0x412b30) and the B1 01 with which the client introduces itself to the new one
// on its hello (0x4c1e20 calls 0x412bb0). The lab's GameServer 0.97 has neither: every byte comes from the client's
// ASM, *static*.
namespace Client::Protocol::Session
{
// 0x4e5073..0x4e5080: the 0x24 bytes from pkt+4 that 0x412aa0 copies to +0x18 of 0x6eed7c's object: the host at +0x18
// (pkt+4), the port at +0x28 (pkt+0x14) and the four dwords of +0x2c..+0x3b (pkt+0x18..0x27) that 0x412bb0 returns as
// they are. Nobody reads +0x2a and +0x2b (pkt+0x16 and 0x17).
inline constexpr std::size_t MapServerMoveBytes = 0x24;
inline constexpr std::size_t MapServerCodesSize = 0x10;
using MapServerCodes = std::array<std::byte, MapServerCodesSize>;

struct MapServerMove
{
    // +0x18: what 0x4c1340 takes as text, up to the first 0. A 16-byte host without a 0 runs on into the port and the
    // codes, of the same object; with no 0 in the 0x24 bytes the read leaves the object (Q-C1402) and `hostEnds` stays
    // false.
    std::string host;
    bool hostEnds = true;
    // +0x28: MOV AX, word: the low byte first.
    std::uint16_t port = 0;
    MapServerCodes codes{};
};

// B1 00 (0x4e5056): WrongPacket with another opcode or subcode, TooShort without the 0x24 bytes from pkt+4. It reads at
// fixed offsets from the first byte, in a C2 too (where pkt[4] is both the subcode and the host's first byte).
[[nodiscard]] GAME_API Core::Expected<MapServerMove, Network::ProtocolError>
ReadMapServerMove(const Network::Packet& packet);

// What 0x412bb0 puts in the B1 01. No operator<<: the account is never printed.
struct MapServerAuth
{
    // 0x576792c, the login's account.
    std::string_view account;
    // +0xc of 0x6eed7c's object: the chosen one's name, which 0x4129f0 keeps on entering the world (0x634906).
    std::string_view character;
    MapServerCodes codes{};
    std::uint32_t tick = 0; // 0x412bb0's GetTickCount
    ClientBuild build{};
};

// B1 01 (0x412bb0): C1 45 B1 01, the account in 12 bytes (strcpy onto 12 zeroes and the XOR3 over the 12, 0x4c1690(…,
// 0xc)), the name in 12 (strcpy onto 12 zeroes, without the XOR3, cut at 10 by 0x412c1e), the codes' 16 bytes, the tick
// (u32, low first), the version (0x6c8284[i] − i − 1, "10209") and the serial (0x6c828c); with the XOR32, to encrypt as
// C3. FieldTooLong with an account over 10 bytes: the original's strcpy would overwrite what follows on its stack (the
// login's never passes 10).
[[nodiscard]] GAME_API Core::Expected<Outgoing, Network::ProtocolError> WriteMapServerAuth(const MapServerAuth& auth);
} // namespace Client::Protocol::Session
