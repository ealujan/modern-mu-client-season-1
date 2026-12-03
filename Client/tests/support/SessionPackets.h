#pragma once

#include "Protocol/Session/ServerList.h"

#include "support/Bytes.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

// The session's packets with the servers, written by hand as 04 tells them ("El flujo de conexión"): what the client
// sends, to compare it with what went out, and what the ConnectServer and the GameServer answer, for the FakeSocket's
// script. The tests of the ServerSession (CL4.3 and CL4.4), the AutoLogin and the LoginScene with the session (CL5.5)
// use them.
namespace Client::Tests
{
// The host's length in the F4 03 reply.
inline constexpr std::size_t AddressHostSize = 16;

// The request for the pet's information, as it reaches the wire with its XOR32.
inline std::vector<std::byte> PetInfoRequest()
{
    return Bytes({0xC1, 0x06, 0xA9, 0x20, 0x9C, 0x2F});
}

// The ConnectServer's hello.
inline std::vector<std::byte> Hello()
{
    return Bytes({0xC1, 0x04, 0x00, 0x01});
}

// The list request, F4 02.
inline std::vector<std::byte> ListRequest()
{
    return Bytes({0xC1, 0x04, 0xF4, 0x02});
}

// Joins several packets, as they arrive in one read or as they go out in `sent`.
inline std::vector<std::byte> Join(std::initializer_list<std::vector<std::byte>> parts)
{
    std::vector<std::byte> joined;
    for (const std::vector<std::byte>& part : parts)
    {
        joined.insert(joined.end(), part.begin(), part.end());
    }
    return joined;
}

// The list as main.exe reads it (F4 06): the count in two big-endian bytes and, per server, the code in little endian,
// the load and a byte that is not read.
inline std::vector<std::byte> ServerListWithLoads(std::span<const Protocol::Session::ServerEntry> entries)
{
    const std::size_t size = 7 + 4 * entries.size();
    std::vector<std::byte> bytes =
        Bytes({0xC2, static_cast<int>(size >> 8), static_cast<int>(size & 0xFF), 0xF4, 0x06,
               static_cast<int>(entries.size() >> 8), static_cast<int>(entries.size() & 0xFF)});
    for (const Protocol::Session::ServerEntry& entry : entries)
    {
        const std::vector<std::byte> written = Bytes({entry.code & 0xFF, entry.code >> 8, entry.load, 0x00});
        bytes.insert(bytes.end(), written.begin(), written.end());
    }
    return bytes;
}

// The list with the load at 0.
inline std::vector<std::byte> ServerList(std::initializer_list<std::uint16_t> codes)
{
    std::vector<Protocol::Session::ServerEntry> entries;
    for (const std::uint16_t code : codes)
    {
        entries.push_back(Protocol::Session::ServerEntry{code, 0});
    }
    return ServerListWithLoads(entries);
}

// The F4 03 reply: the host in 16 bytes with \0 after it and the port in little endian.
inline std::vector<std::byte> AddressReply(std::string_view host, std::uint16_t port)
{
    std::vector<std::byte> bytes = Bytes({0xC1, 0x16, 0xF4, 0x03});
    const std::span<const std::byte> text = BytesOf(host);
    bytes.insert(bytes.end(), text.begin(), text.end());
    bytes.resize(4 + AddressHostSize);
    const std::vector<std::byte> portBytes = Bytes({port & 0xFF, port >> 8});
    bytes.insert(bytes.end(), portBytes.begin(), portBytes.end());
    return bytes;
}

// The F4 05 reply of a busy server, with the server's byte, which nobody reads.
inline std::vector<std::byte> BusyReply()
{
    return Bytes({0xC1, 0x05, 0xF4, 0x05, 0x00});
}

// The GameServer's hello (F1 00): the result, the player's index (5, in big endian) and the version, 5 bytes without
// \0.
inline std::vector<std::byte> GameHello(int result, std::string_view version)
{
    std::vector<std::byte> bytes = Bytes({0xC1, 0x0C, 0xF1, 0x00, result, 0x00, 0x05});
    const std::span<const std::byte> text = BytesOf(version);
    bytes.insert(bytes.end(), text.begin(), text.end());
    return bytes;
}

// The login's reply (F1 01).
inline std::vector<std::byte> LoginResult(int result)
{
    return Bytes({0xC1, 0x05, 0xF1, 0x01, result});
}

// The logout reply (F1 02): with 0, the order to close the game (Q-C106).
inline std::vector<std::byte> LogoutResult(int result)
{
    return Bytes({0xC1, 0x05, 0xF1, 0x02, result});
}
} // namespace Client::Tests
