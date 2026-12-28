#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Session/ClientBuild.h"
#include "Network/ProtocolError.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

// The GameServer login: the request (F1 01), its reply and the warning of a C3/C4 that failed to decrypt (F1 03)
// (04-protocolo.md, "El flujo de conexión"; 03-red-y-cifrado.md, "C3/C4"; CL2.5). Both the client sends carry the
// XOR32 and go out encrypted as C3.
namespace Client::Protocol::Session
{
// The size of the account and the password in the login: 10 bytes each, padded with \0.
inline constexpr std::size_t CredentialSize = 10;

// No operator<<: the account and the password are never printed.
struct LoginRequest
{
    std::string_view account;
    std::string_view password;
    std::uint32_t tick; // the client's GetTickCount
    ClientBuild build{};
};

// F1 01: C1 31 F1 01, the account and the password in 10 bytes each (padded with \0, with the XOR3 over the field's 10
// bytes, as 0x4c1690), the tick (u32 little-endian), the build's version and serial; with the XOR32, to encrypt.
// FieldTooLong with an account or password over CredentialSize bytes. The original does not refuse it: 0x641bf0
// strcpys the account into a zeroed 10-byte buffer with 2 spare before the password's, so 11 or 12 bytes go out cut
// to 10; only the login scene's text field limits it (CL5; Q-C43). An empty one is written all the same: the original
// does not send it (0x641bf0 checks both lengths first), and the login scene decides that. A \0 in the middle is
// copied as one more byte where the original's strcpy would stop: a text field cannot type it.
[[nodiscard]] GAME_API Core::Expected<Outgoing, Network::ProtocolError> WriteLoginRequest(const LoginRequest& request);

// The login result that accepts it.
inline constexpr std::uint8_t LoginAccepted = 1;

// The F1 01 reply: C1 05 F1 01 and the result. The client's own login without the XOR32 has the same shape (C1 F1 01
// and more) and reads too: CL4 tells them apart by direction.
[[nodiscard]] GAME_API Core::Expected<std::uint8_t, Network::ProtocolError>
ReadLoginResult(const Network::Packet& packet);

// F1 03: C1 06 F1 03 06 00, with the XOR32, to encrypt. The original sends it when an incoming C3/C4 has a bad checksum
// (03, "C3/C4"; DecryptPacket with ChecksumMismatch or NotWholeBlocks).
[[nodiscard]] GAME_API Outgoing WriteDecryptErrorReport();

// F1 03: C1 06 F1 03 00 F3, with the XOR32, to encrypt. The F3 03 reply that arrives in clear sends it instead of
// entering the world (0x4c396a; 04, "La entrada al mundo").
[[nodiscard]] GAME_API Outgoing WriteClearWorldEntryReport();
} // namespace Client::Protocol::Session
