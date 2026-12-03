#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// The GameServer's 03: the key the client sums its own executable with, and the sum sent back. The GS sends it on
// entering the world (GCCheckMainExeKeySend, from gObjSetCharacter) and closes the connection if the reply takes three
// seconds (gObjSecondProc, `CheckSumTime`). 04-protocolo.md, "La suma del ejecutable (03)", and Q-C319. Static, ASM
// c32bbd5f.
namespace Client::Protocol::Session
{
// The key: C1 06 03, a padding byte and the key (u16 little-endian) at pkt[4..5], which 0x4e16c0 reads without checking
// the size (0x4e1843..0x4e1846). WrongPacket if not a C1 03, and TooShort without the key: the original reads it all
// the same, from whatever its buffer holds.
[[nodiscard]] GAME_API Core::Expected<std::uint16_t, Network::ProtocolError>
ReadMainCheckKey(const Network::Packet& packet);

// 0x4ad3d0: the table the key hides. The GS builds it with the table in bits 0..3 and 6..15 and six rand() bits between
// (EncryptCheckSumKey) and encrypts it with 0xB479; the client decrypts it and joins both pieces.
[[nodiscard]] GAME_API std::uint16_t MainCheckTable(std::uint16_t key);

// 0x4ad400: the sum of the executable's image with the table, four bytes at a time (u32 little-endian) from the start
// while the offset is at most size − 4, so the bytes left at the end do not count. Under four bytes the original reads
// past the buffer (size − 4 wraps unsigned): MuRet returns empty (Q-C319).
[[nodiscard]] GAME_API Core::Expected<std::uint32_t, std::string> MainCheckSum(std::span<const std::byte> image,
                                                                               std::uint16_t table);

// 0x4ad270: the executable's name from the command line (GetCommandLineA at 0x4ad4d6): what follows the line's last
// backslash (if any), cut at the first space, quote, slash or backslash. It is relative to the current folder, where
// CreateFileA opens it (0x4ad51b and 0x4aec13).
[[nodiscard]] GAME_API std::string MainCheckFileName(std::string_view commandLine);

// The reply, 0x4e16c0: C1 08 03, the 0 byte that aligns the sum and the sum (u32 little-endian), with the XOR32, to
// encrypt (it goes out as C3, 0x4e1ad6).
[[nodiscard]] GAME_API Outgoing WriteMainCheckReply(std::uint32_t sum);
} // namespace Client::Protocol::Session
