#include "support/FakeServers.h"

#include "Core/IClock.h"
#include "Network/Connection.h"
#include "Network/EncryptedPacket.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Session/BuildConstants.h"

#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/Packets.h"
#include "Protocol/Opcodes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// The host the F4 03 gives: the fake GS's.
constexpr std::string_view Loopback = "127.0.0.1";
// The host's length in the F4 03, with its \0 (04 § El flujo de conexión).
constexpr std::size_t AddressHostSize = 16;
// The player's index the GS's hello gives: any one.
constexpr int PlayerIndex = 5;
// The XOR the lab's GS applies to each byte it sends (03 § La capa de FoxAnti).
constexpr std::byte FoxAntiXor{0xAA};
// The login's length, unencrypted (04: "login (49 B lógicos)").
constexpr std::size_t LoginSize = 0x31;
// The keepalive's: C1 0C 0E 00, the tick and the two speeds (04).
constexpr std::size_t KeepaliveSize = 0x0C;
// Where a C1's subcode is: after the type, the length and the opcode.
constexpr std::size_t SubcodeIndex = 3;

// What the client sends, as it reaches 04's wire: the A9 with its XOR32, the F4 02, and the F4 03 with code 400 that
// FoxAnti turned into 0.
std::vector<std::byte> PetInfoRequest()
{
    return Bytes({0xC1, 0x06, 0xA9, 0x20, 0x9C, 0x2F});
}

std::vector<std::byte> ListRequest()
{
    return Bytes({0xC1, 0x04, 0xF4, 0x02});
}

std::vector<std::byte> ServerSelect()
{
    return Bytes({0xC1, 0x06, 0xF4, 0x03, 0x00, 0x00});
}

// What the CS answers: the hello, the lab's list (one server, 0) and the address.
std::vector<std::byte> ConnectHello()
{
    return Bytes({0xC1, 0x04, 0x00, 0x01});
}

std::vector<std::byte> LabServerList()
{
    return Bytes({0xC2, 0x00, 0x0A, 0xF4, 0x02, 0x01, 0x00, 0x00, 0x00, 0xCC});
}

std::vector<std::byte> AddressReply(std::uint16_t port)
{
    std::vector<std::byte> bytes = Bytes({0xC1, 0x16, 0xF4, 0x03});
    const std::span<const std::byte> host = BytesOf(Loopback);
    bytes.insert(bytes.end(), host.begin(), host.end());
    bytes.resize(bytes.size() + AddressHostSize - host.size());
    const std::vector<std::byte> portBytes = Bytes({port & 0xFF, port >> 8});
    bytes.insert(bytes.end(), portBytes.begin(), portBytes.end());
    return bytes;
}

// What the GS answers, in clear: the accepted hello, with the client's version, and the accepted login.
std::vector<std::byte> GameHello()
{
    std::vector<std::byte> bytes = Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x01, 0x00, PlayerIndex});
    const std::span<const std::byte> version = BytesOf(Protocol::Session::ClientVersion);
    bytes.insert(bytes.end(), version.begin(), version.end());
    return bytes;
}

std::vector<std::byte> LoginAccepted()
{
    return Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01});
}

// The character list the GS answers to the F3 00: two, with synthetic names.
std::vector<std::byte> CharacterList()
{
    return CharacterListBytes({{0, "char0001"}, {2, "char0002"}});
}

bool IsEncrypted(const Network::Packet& packet)
{
    return packet.Type() == Network::PacketType::C3 || packet.Type() == Network::PacketType::C4;
}

// Whether `plain`, without its XOR32, is an F1 01 of the login's length.
bool IsLoginRequest(const Network::Packet& plain)
{
    const Network::Packet clear = Network::Xor32Decode(plain);
    const std::span<const std::byte> bytes = clear.Bytes();
    return clear.Type() == Network::PacketType::C1 && bytes.size() == LoginSize &&
           clear.Opcode() == Protocol::JoinOpcode &&
           Network::Subcode{std::to_integer<std::uint8_t>(bytes[SubcodeIndex])} == Protocol::Join::LoginSubcode;
}
// Whether `plain`, without its XOR32, is a keepalive (0E) of its length.
bool IsKeepalive(const Network::Packet& plain)
{
    const Network::Packet clear = Network::Xor32Decode(plain);
    return clear.Type() == Network::PacketType::C1 && clear.Bytes().size() == KeepaliveSize &&
           clear.Opcode() == Protocol::KeepaliveOpcode;
}
} // namespace

FakeServers::FakeServers(Network::ConnectionKeys serverKeys) : m_keys(serverKeys) {}

FakeServers::FakeServers(Network::ConnectionKeys serverKeys, Core::IClock& clock, Core::Duration idleTimeout)
    : m_keys(serverKeys), m_clock(&clock), m_idleTimeout(idleTimeout)
{
}

std::uint16_t FakeServers::ConnectServerPort() const
{
    return m_connectServer.Port();
}

std::uint16_t FakeServers::GameServerPort() const
{
    return m_gameServer.Port();
}

void FakeServers::Poll()
{
    PollConnectServer();
    PollGameServer();
}

bool FakeServers::SawLogin() const
{
    return m_gameStep == GameStep::LoggedIn;
}

const std::optional<Network::Packet>& FakeServers::Login() const
{
    return m_login;
}

std::size_t FakeServers::Keepalives() const
{
    return m_keepalives;
}

bool FakeServers::IdleExpired() const
{
    return m_idleExpired;
}

const std::optional<Network::Packet>& FakeServers::CharacterSelect() const
{
    return m_characterSelect;
}

bool FakeServers::ClientLeftTheConnectServer() const
{
    return m_connectStep == ConnectStep::Answered && m_connectServer.ClientClosed();
}

const std::vector<std::string>& FakeServers::Complaints() const
{
    return m_complaints;
}

// The CS does not greet on accept: it waits for the A9, as on 04's wire. A single client: it does not accept another,
// because Accept would drop the one it has.
void FakeServers::PollConnectServer()
{
    if (m_connectStep == ConnectStep::WaitingClient)
    {
        if (!m_connectServer.Accept())
        {
            return;
        }
        m_connectStep = ConnectStep::WaitingPetInfoRequest;
    }
    if (m_connectStep == ConnectStep::Stopped || m_connectServer.ClientClosed())
    {
        return;
    }
    m_connectReader.Feed(m_connectServer.Read());
    bool failed = false;
    while (m_connectStep != ConnectStep::Stopped)
    {
        const std::optional<Network::Packet> packet = NextPacket(m_connectReader, failed);
        if (failed)
        {
            StopConnectServer("el ConnectServer no puede cortar lo que mandó el cliente");
        }
        if (!packet)
        {
            return;
        }
        OnConnectServerPacket(*packet);
    }
}

// El GS saluda primero, apenas acepta.
void FakeServers::PollGameServer()
{
    if (m_gameStep == GameStep::WaitingClient)
    {
        if (!m_gameServer.Accept())
        {
            return;
        }
        m_gameStep = GameStep::WaitingLogin;
        if (m_clock)
        {
            m_lastKeepalive = m_clock->Now();
        }
        SendFromTheGameServer(GameHello());
    }
    if (m_gameStep == GameStep::Stopped || m_gameServer.ClientClosed())
    {
        return;
    }
    m_gameReader.Feed(m_gameServer.Read());
    bool failed = false;
    while (m_gameStep != GameStep::Stopped)
    {
        const std::optional<Network::Packet> packet = NextPacket(m_gameReader, failed);
        if (failed)
        {
            StopGameServer("el GameServer no puede cortar lo que mandó el cliente");
        }
        if (!packet)
        {
            CheckGameServerIdle();
            return;
        }
        OnGameServerPacket(*packet);
    }
}

void FakeServers::CheckGameServerIdle()
{
    if (m_gameStep == GameStep::Stopped || !m_clock || m_idleTimeout <= Core::Duration::zero() || !m_lastKeepalive ||
        m_clock->Now() - *m_lastKeepalive < m_idleTimeout)
    {
        return;
    }
    m_idleExpired = true;
    m_gameServer.CloseClient();
    m_gameStep = GameStep::Stopped;
}

void FakeServers::OnConnectServerPacket(const Network::Packet& packet)
{
    switch (m_connectStep)
    {
    case ConnectStep::WaitingPetInfoRequest:
        if (Expect(packet, PetInfoRequest(), "el A9"))
        {
            m_connectServer.Write(ConnectHello());
            m_connectStep = ConnectStep::WaitingListRequest;
        }
        return;
    case ConnectStep::WaitingListRequest:
        if (Expect(packet, ListRequest(), "el pedido de la lista (F4 02)"))
        {
            m_connectServer.Write(LabServerList());
            m_connectStep = ConnectStep::WaitingServerSelect;
        }
        return;
    case ConnectStep::WaitingServerSelect:
        if (Expect(packet, ServerSelect(), "la elección del servidor 0 (F4 03)"))
        {
            m_connectServer.Write(AddressReply(m_gameServer.Port()));
            m_connectStep = ConnectStep::Answered;
        }
        return;
    case ConnectStep::Answered:
        StopConnectServer("el ConnectServer recibió un paquete después de dar la dirección");
        return;
    case ConnectStep::WaitingClient:
    case ConnectStep::Stopped:
        return;
    }
}

// Before authenticating a 0E may also arrive: the original timer does not wait for the login. All the C3s share this
// connection's serial sequence.
void FakeServers::OnGameServerPacket(const Network::Packet& packet)
{
    if (m_gameStep == GameStep::LoggedIn)
    {
        OnAfterLogin(packet);
        return;
    }
    if (!IsEncrypted(packet))
    {
        StopGameServer("el GameServer esperaba login o keepalive cifrado y llegó un paquete en claro");
        return;
    }
    auto decrypted = Network::DecryptPacket(packet, m_keys.decryption, m_gameSerials);
    if (!decrypted.HasValue())
    {
        StopGameServer("el GameServer no descifra lo que llegó con su clave");
        return;
    }
    if (decrypted.Value().serial != Network::SerialCheck::InOrder)
    {
        StopGameServer("el paquete previo al login no trae el serial que seguía");
        return;
    }
    if (IsKeepalive(decrypted.Value().packet))
    {
        OnKeepalive();
        return;
    }
    if (!IsLoginRequest(decrypted.Value().packet))
    {
        StopGameServer("el GameServer esperaba login (F1 01) o keepalive (0E) y llegó otra cosa");
        return;
    }
    m_login = std::move(decrypted).Value().packet;
    m_gameStep = GameStep::LoggedIn;
    SendFromTheGameServer(LoginAccepted());
}

// After the login, the client sends the keepalive encrypted and the F3s in clear (04).
void FakeServers::OnAfterLogin(const Network::Packet& packet)
{
    if (IsEncrypted(packet))
    {
        const auto decrypted = Network::DecryptPacket(packet, m_keys.decryption, m_gameSerials);
        if (!decrypted.HasValue() || decrypted.Value().serial != Network::SerialCheck::InOrder)
        {
            StopGameServer("el GameServer no descifra en orden lo que llegó después del login");
            return;
        }
        if (!IsKeepalive(decrypted.Value().packet))
        {
            StopGameServer("el GameServer recibió después del login algo cifrado que no es un keepalive");
            return;
        }
        OnKeepalive();
        return;
    }
    OnCharacterPacket(packet);
}

// Only the already validated 0E keeps the GS open with a synthetic deadline.
void FakeServers::OnKeepalive()
{
    ++m_keepalives;
    if (m_clock)
    {
        m_lastKeepalive = m_clock->Now();
    }
}

// An F3 00 of 4 bytes, once, which answers with the list; and an F3 03 with the name, after the list, which it keeps.
void FakeServers::OnCharacterPacket(const Network::Packet& packet)
{
    Network::Packet clear = Network::Xor32Decode(packet);
    const std::span<const std::byte> bytes = clear.Bytes();
    const bool isCharacter = clear.Type() == Network::PacketType::C1 && clear.Opcode() == Protocol::CharacterOpcode &&
                             bytes.size() > SubcodeIndex;
    const Network::Subcode subcode{isCharacter ? std::to_integer<std::uint8_t>(bytes[SubcodeIndex])
                                               : std::uint8_t{0xFF}};
    if (subcode == Protocol::Character::ListSubcode && bytes.size() == 4 && !m_characterListSent)
    {
        m_characterListSent = true;
        SendClearFromTheGameServer(CharacterList());
        return;
    }
    if (subcode == Protocol::Character::SelectSubcode && m_characterListSent && !m_characterSelect)
    {
        m_characterSelect = std::move(clear);
        return;
    }
    StopGameServer("el GameServer recibió en claro después del login algo que no es el F3 00 ni el F3 03 del guion");
}

std::optional<Network::Packet> FakeServers::NextPacket(Network::PacketReader& reader, bool& failed)
{
    auto next = reader.Next();
    if (!next.HasValue())
    {
        failed = true;
        return std::nullopt;
    }
    return std::move(next).Value();
}

bool FakeServers::Expect(const Network::Packet& packet, const std::vector<std::byte>& expected, std::string_view what)
{
    if (std::ranges::equal(packet.Bytes(), expected))
    {
        return true;
    }
    StopConnectServer(std::format("el ConnectServer esperaba {} del 04 y llegó otra cosa", what));
    return false;
}

void FakeServers::StopConnectServer(std::string complaint)
{
    m_complaints.push_back(std::move(complaint));
    m_connectServer.CloseClient();
    m_connectStep = ConnectStep::Stopped;
}

void FakeServers::StopGameServer(std::string complaint)
{
    m_complaints.push_back(std::move(complaint));
    m_gameServer.CloseClient();
    m_gameStep = GameStep::Stopped;
}

void FakeServers::SendClearFromTheGameServer(std::vector<std::byte> plain)
{
    for (std::byte& value : plain)
    {
        value ^= FoxAntiXor;
    }
    m_gameServer.Write(plain);
}

void FakeServers::SendFromTheGameServer(const std::vector<std::byte>& plain)
{
    auto encrypted = Network::EncryptPacket(PacketOf(plain), m_keys.encryption, m_gameSerials);
    if (!encrypted.HasValue())
    {
        StopGameServer("el GameServer no pudo cifrar lo que contesta");
        return;
    }
    std::vector<std::byte> bytes = std::move(encrypted).Value().TakeBytes();
    for (std::byte& value : bytes)
    {
        value ^= FoxAntiXor;
    }
    m_gameServer.Write(bytes);
}
} // namespace Client::Tests
