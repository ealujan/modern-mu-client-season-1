#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include <cstdint>

// Leaving the game with the GameServer: the F1 02 reply, which the GS sends to close the game, go back to the selection
// or to the server list, and what the client sends to follow it (04-protocolo.md, "El flujo de conexión", F1 02;
// Q-C106, Q-C79 and Q-C211 to Q-C215).
namespace Client::Protocol::Session
{
// The result that closes the game: 0x4c2710 sends SendMessageA(WM_DESTROY) (0x4c391b), in any scene, encrypted or not.
// With 1 it goes to the selection and with 2 to the list (Q-C79); with another it does nothing. The GS sends them by
// its CloseType (GCCloseMsgSend, in the server research).
inline constexpr std::uint8_t LogoutQuitsTheGame = 0;
// The result that goes back to the selection: encrypted, 0x4c2710 clears the game, moves to scene 4 and asks for the
// list (0x4c3626..0x4c390f); in clear it only warns with F1 03 00 F1 (06, "La vuelta a la selección").
inline constexpr std::uint8_t LogoutReturnsToSelection = 1;
// The one back to the server list: the Esc window's 1 asks for it (0x647e28) and the GS answers with the same (Q-C79).
inline constexpr std::uint8_t LogoutReturnsToServerList = 2;

// The F1 02 reply: C1 05 F1 02 and the result. The GS sends it as C3, decrypted to C1 by now (Q-C10). WrongPacket if it
// is not a C1 F1 02, and TooShort without the result: the original reads pkt[4] all the same, whatever its buffer
// holds.
[[nodiscard]] GAME_API Core::Expected<std::uint8_t, Network::ProtocolError>
ReadLogoutResult(const Network::Packet& packet);

// F1 02: C1 05 F1 02 and the type, with the XOR32, to encrypt (0x647f60 builds it with 0x648025's key and sends it as
// C3). The GS answers with the F1 02 reply of the same type (CL8, milestone 8).
[[nodiscard]] GAME_API Outgoing WriteLogoutRequest(std::uint8_t kind);
// F1 03: C1 06 F1 03 00 F1, with the XOR32, to encrypt. An F1 02 with 1 or 2 in clear sends it instead of changing
// scene (0x4c2f64..0x4c35dd with 1, 0x4c2787..0x4c2ef2 with 2; static): the clear F3 03 warning's shape, with the
// packet's F1 in the last byte.
[[nodiscard]] GAME_API Outgoing WriteClearLogoutReport();

// C1 03 31, in clear without XOR32: no bytes after the opcode. 0x419900 sends it (0x419a0e), which going back to the
// selection calls from 0x4c2480 (0x4c2546), and 0x4499b0 again (0x449ad1) from 0x657670 with 0x723c80's box empty
// (Q-C214). What the GameServer does with it is unread: the name comes from what the client does on sending it, closing
// its own (+0x21383 of [0x710148] at 0, 0x724580 and 0x724584 at 0; inferred).
[[nodiscard]] GAME_API Outgoing WriteWindowClose();
} // namespace Client::Protocol::Session
