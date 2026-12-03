#pragma once

#include <cstddef>
#include <string_view>

// The constants of build c32bbd5f that travel in the protocol, in one place (04-protocolo.md, "El flujo de conexión",
// F1 00 and F1 01; CL2.5). The original keeps each on its own: the version at 0x6c8284, obfuscated, and the serial as
// text at 0x6c828c, which the login writer copies (0x641bf0). The lab's muproxy.log client is another build: it sends
// another version, 09908, in the same place of the login.
namespace Client::Protocol::Session
{
// The version's size on the wire, without \0: the F1 00 hello carries it at +7 and the F1 01 login sends it at +28.
inline constexpr std::size_t VersionSize = 5;

// The client's version. 0x6c8284 stores each byte plus its index plus 1 (32 32 35 34 3E), and 0x4c1e20 compares it so,
// byte by byte, with the hello's.
inline constexpr std::string_view ClientVersion = "10209";
static_assert(ClientVersion.size() == VersionSize);

// The serial's size in the login, without \0: it goes at +33, last.
inline constexpr std::size_t SerialSize = 16;

// The client's serial, at 0x6c828c with its \0, which the GameServer compares with its own (the server research's
// PMSG_IDPASS, gameserver/src/reconstructed/).
inline constexpr std::string_view ClientSerial = "MULORDSVERSAO102";
static_assert(ClientSerial.size() == SerialSize);
} // namespace Client::Protocol::Session
