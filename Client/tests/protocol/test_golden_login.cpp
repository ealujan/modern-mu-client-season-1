#include "Core/ByteReader.h"
#include "Crypto/SimpleModulus.h"
#include "Crypto/SimpleModulusKeyFile.h"
#include "Network/EncryptedPacket.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/Hello.h"
#include "Protocol/Session/Keepalive.h"
#include "Protocol/Session/Login.h"
#include "Protocol/Session/ServerList.h"

#include "support/Bytes.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/KeyFiles.h"
#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"
#include "support/WireCapture.h"
#include "support/WirePackets.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// The login's packets against the lab's wire (support/WireCapture.h, MU_CLIENT_WIRE_DIR): the original client's C3s,
// decrypted with Dec1.dat (the server's key) and without the XOR32, and the ConnectServer's and GameServer's replies,
// read with Protocol. The wire carries the player's login: these tests count and check headers, opcodes, sizes and the
// version, and compare with SameBytesWithoutValues. Nothing of the account, password or serial is checked, and no
// message prints a wire byte. The muproxy.log is the historical build's: its version is 09908, not this ClientVersion.
namespace
{
using Client::Core::ByteReader;
using Client::Crypto::DecryptionKey;
using Client::Crypto::LoadDecryptionKey;
using Client::Network::DecryptPacket;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::PacketType;
using Client::Network::Xor32Decode;
using Client::Protocol::Session::HelloAccepted;
using Client::Protocol::Session::LoginAccepted;
using Client::Protocol::Session::ReadLoginResult;
using Client::Protocol::Session::ReadServerAddress;
using Client::Protocol::Session::ReadServerHello;
using Client::Protocol::Session::VersionSize;
using Client::Protocol::Session::WriteKeepalive;
using Client::Protocol::Session::WriteServerListRequest;
using Client::Protocol::Session::WriteServerSelect;
using Client::Tests::Bytes;
using Client::Tests::BytesOf;
using Client::Tests::CutPackets;
using Client::Tests::LoadKeyFile;
using Client::Tests::ParseWireCapture;
using Client::Tests::ReadFileBytes;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::Unmasked;
using Client::Tests::WireConnection;
using Client::Tests::WireDirection;

using ByteVector = std::vector<std::byte>;

// The log the lab's proxy wrote.
constexpr std::string_view CaptureFile = "muproxy.log";

// The proxy's ports: in front of the lab's ConnectServer and GameServer.
constexpr std::uint16_t ConnectServerPort = 44405;
constexpr std::uint16_t GameServerPort = 55901;

// FoxAnti's mask on everything the lab's GameServer sends: each byte XOR 0xAA.
constexpr std::byte FoxAntiMask{0xAA};

// The opcodes and subcodes looked for on the wire (04, "El flujo de conexión").
constexpr Client::Network::Opcode ConnectOpcode{0xF1};   // F1: saludo, login, cierre y aviso
constexpr std::uint8_t HelloSubcode = 0x00;              // F1 00, the hello
constexpr std::uint8_t LoginSubcode = 0x01;              // F1 01, the login and its reply
constexpr std::uint8_t CloseSubcode = 0x02;              // F1 02, which the server's research calls close
constexpr Client::Network::Opcode KeepaliveOpcode{0x0E}; // 0E, the keepalive
constexpr Client::Network::Opcode ServerListOpcode{0xF4};
constexpr std::uint8_t ListRequestSubcode = 0x02; // F4 02, asking for the list, and the lab's list
constexpr std::uint8_t AddressSubcode = 0x03;     // F4 03, choosing and the reply

// Where the subcode is in a C1.
constexpr std::size_t SubcodeOffset = 3;

// The login's size, where it carries the version, and the muproxy.log build's.
constexpr std::size_t LoginSize = 49;
constexpr std::size_t LoginVersionOffset = 28;
constexpr std::string_view CaptureVersion = "09908";

// A keepalive's size, and where it carries the tick; the two speeds follow.
constexpr std::size_t KeepaliveSize = 12;
constexpr std::size_t KeepaliveTickOffset = 4;

// The size of the F1 02 the client sends.
constexpr std::size_t CloseSize = 5;

// The GameServer the lab's ConnectServer points to.
constexpr std::string_view GameServerHost = "172.16.198.1";

// The code that reaches the ConnectServer in the F4 03: main.exe picks 400 and FoxAnti subtracts 400 (04, "F4 03").
constexpr std::uint16_t WireServerCode = 0;

// A C1's subcode without the XOR32, or std::nullopt if it has none.
std::optional<std::uint8_t> SubcodeOf(const Packet& plain)
{
    if (plain.Bytes().size() <= SubcodeOffset)
    {
        return std::nullopt;
    }
    return std::to_integer<std::uint8_t>(plain.Bytes()[SubcodeOffset]);
}

class GoldenLogin : public Client::Tests::WireDataTest
{
protected:
    void SetUp() override
    {
        WireDataTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        const auto path = WireFile(CaptureFile);
        ASSERT_TRUE(path.has_value());
        const auto file = ReadFileBytes(*path);
        ASSERT_TRUE(file.has_value()) << "no se pudo leer " << CaptureFile;
        auto parsed = ParseWireCapture(std::string_view(file->data(), file->size()));
        ASSERT_TRUE(parsed.HasValue()) << CaptureFile << ": la línea " << parsed.Error().line << " no se entiende";
        m_connections = std::move(parsed).Value();
        m_dec1 = LoadKeyFile(WireFile("Dec1.dat"), LoadDecryptionKey);
        ASSERT_TRUE(m_dec1.has_value());
    }

    // The packets of one direction of connection `index`, with mask `mask` undone.
    std::vector<Packet> PacketsOf(std::size_t index, WireDirection direction, std::byte mask) const
    {
        const std::vector<ByteVector> unmasked = Unmasked(m_connections[index].Reads(direction), mask);
        const std::vector<std::span<const std::byte>> reads(unmasked.begin(), unmasked.end());
        return CutPackets(reads, index);
    }

    std::vector<WireConnection> m_connections;
    std::optional<DecryptionKey> m_dec1;
};

// What was found in the client's C3s.
struct ClientCounts
{
    std::size_t f1 = 0;
    std::size_t logins = 0;
    std::size_t closes = 0;
    std::size_t otherF1 = 0;
    std::size_t keepalives = 0;
};

// Checks a login: 49 bytes, C1 31 F1 01 and the muproxy.log build's version at +28.
void CheckLogin(const Packet& plain, std::size_t index)
{
    const std::span<const std::byte> bytes = plain.Bytes();
    ASSERT_EQ(bytes.size(), LoginSize) << "conexión " << index;
    EXPECT_TRUE(SameBytesWithoutValues(bytes.first(4), Bytes({0xC1, 0x31, 0xF1, 0x01}))) << "conexión " << index;
    EXPECT_TRUE(SameBytesWithoutValues(bytes.subspan(LoginVersionOffset, VersionSize), BytesOf(CaptureVersion)))
        << "conexión " << index;
}

// Checks a keepalive: 12 bytes starting with C1 0C 0E 00 and, with its tick and speeds, WriteKeepalive gives the
// original client's bytes, with the XOR32.
void CheckKeepalive(const Packet& encoded, const Packet& plain, std::size_t index)
{
    const std::span<const std::byte> bytes = plain.Bytes();
    ASSERT_EQ(bytes.size(), KeepaliveSize) << "conexión " << index;
    EXPECT_TRUE(SameBytesWithoutValues(bytes.first(4), Bytes({0xC1, 0x0C, 0x0E, 0x00}))) << "conexión " << index;
    ByteReader fields(bytes.subspan(KeepaliveTickOffset));
    const auto tick = fields.ReadU32Le();
    const auto attackSpeed = fields.ReadU16Le();
    const auto magicSpeed = fields.ReadU16Le();
    ASSERT_TRUE(tick && attackSpeed && magicSpeed) << "conexión " << index;
    const auto written = WriteKeepalive({*tick, *attackSpeed, *magicSpeed});
    EXPECT_TRUE(SameBytesWithoutValues(written.packet.Bytes(), encoded.Bytes())) << "conexión " << index;
}

// The original client's 183 C3s to the GameServer, decrypted and without the XOR32: 9 are F1, of which 7 are the
// 49-byte login and 2 the 5-byte F1 02; 156 are the 12-byte keepalive. The F1's subcode travels with the XOR32: it is
// checked after undoing it.
TEST_F(GoldenLogin, FindsTheLoginsAndKeepalivesThatTheClientSent)
{
    ClientCounts counts;
    for (std::size_t index = 0; index < m_connections.size(); ++index)
    {
        if (m_connections[index].port != GameServerPort)
        {
            continue;
        }
        PacketSerials serials;
        for (const Packet& packet : PacketsOf(index, WireDirection::ClientToServer, std::byte{0}))
        {
            if (packet.Type() != PacketType::C3)
            {
                continue;
            }
            const auto decrypted = DecryptPacket(packet, *m_dec1, serials);
            ASSERT_TRUE(decrypted.HasValue()) << "conexión " << index;
            const Packet& encoded = decrypted.Value().packet;
            const Packet plain = Xor32Decode(encoded);
            if (encoded.Opcode() == KeepaliveOpcode)
            {
                ++counts.keepalives;
                CheckKeepalive(encoded, plain, index);
                continue;
            }
            if (encoded.Opcode() != ConnectOpcode)
            {
                continue;
            }
            ++counts.f1;
            const std::optional<std::uint8_t> subcode = SubcodeOf(plain);
            if (subcode == LoginSubcode)
            {
                ++counts.logins;
                CheckLogin(plain, index);
            }
            else if (subcode == CloseSubcode)
            {
                ++counts.closes;
                EXPECT_EQ(plain.Bytes().size(), CloseSize) << "conexión " << index;
            }
            else
            {
                ++counts.otherF1;
            }
        }
    }

    EXPECT_EQ(counts.f1, 9u);
    EXPECT_EQ(counts.logins, 7u);
    EXPECT_EQ(counts.closes, 2u);
    EXPECT_EQ(counts.otherF1, 0u);
    EXPECT_EQ(counts.keepalives, 156u);
}

// The GameServer's replies, with the 0xAA undone by hand (until CL2.4): in each of the 8 connections the first is the
// hello, which ReadServerHello reads with the accepting result and version 09908, and the 7 logins are accepted.
TEST_F(GoldenLogin, ReadsTheHellosAndLoginResultsOfTheGameServer)
{
    std::size_t connectionsWithAHelloFirst = 0;
    std::size_t hellos = 0;
    std::size_t accepted = 0;
    for (std::size_t index = 0; index < m_connections.size(); ++index)
    {
        if (m_connections[index].port != GameServerPort)
        {
            continue;
        }
        const std::vector<Packet> packets = PacketsOf(index, WireDirection::ServerToClient, FoxAntiMask);
        if (!packets.empty() && ReadServerHello(packets.front()).HasValue())
        {
            ++connectionsWithAHelloFirst;
        }
        for (const Packet& packet : packets)
        {
            if (packet.Type() != PacketType::C1 || packet.Opcode() != ConnectOpcode)
            {
                continue;
            }
            if (SubcodeOf(packet) == HelloSubcode)
            {
                const auto hello = ReadServerHello(packet);
                ASSERT_TRUE(hello.HasValue()) << "conexión " << index;
                ++hellos;
                EXPECT_TRUE(hello.Value().result == HelloAccepted) << "conexión " << index;
                const std::string_view version(hello.Value().version.data(), hello.Value().version.size());
                EXPECT_TRUE(version == CaptureVersion) << "conexión " << index;
            }
            if (SubcodeOf(packet) == LoginSubcode)
            {
                const auto result = ReadLoginResult(packet);
                ASSERT_TRUE(result.HasValue()) << "conexión " << index;
                if (result.Value() == LoginAccepted)
                {
                    ++accepted;
                }
            }
        }
    }

    EXPECT_EQ(connectionsWithAHelloFirst, 8u);
    EXPECT_EQ(hellos, 8u);
    EXPECT_EQ(accepted, 7u);
}

// With the ConnectServer, in clear: the client's 72 list requests (twice in 8 of the 64 connections) are
// WriteServerListRequest byte by byte, the 8 F4 03 choices are WriteServerSelect with the code FoxAnti leaves, and the
// 8 F4 03 replies point to the lab's GameServer, at the proxy's port.
TEST_F(GoldenLogin, AsksForTheListChoosesAndReadsTheAddressLikeTheConnectServer)
{
    const auto request = WriteServerListRequest();
    const auto select = WriteServerSelect(WireServerCode);
    std::size_t requests = 0;
    std::size_t selects = 0;
    std::size_t addresses = 0;
    for (std::size_t index = 0; index < m_connections.size(); ++index)
    {
        if (m_connections[index].port != ConnectServerPort)
        {
            continue;
        }
        for (const Packet& packet : PacketsOf(index, WireDirection::ClientToServer, std::byte{0}))
        {
            if (packet.Opcode() == ServerListOpcode && SubcodeOf(packet) == ListRequestSubcode)
            {
                ++requests;
                EXPECT_TRUE(SameBytesWithoutValues(packet.Bytes(), request.packet.Bytes())) << "conexión " << index;
            }
            if (packet.Opcode() == ServerListOpcode && SubcodeOf(packet) == AddressSubcode)
            {
                ++selects;
                EXPECT_TRUE(SameBytesWithoutValues(packet.Bytes(), select.packet.Bytes())) << "conexión " << index;
            }
        }
        for (const Packet& packet : PacketsOf(index, WireDirection::ServerToClient, std::byte{0}))
        {
            if (packet.Type() != PacketType::C1 || packet.Opcode() != ServerListOpcode ||
                SubcodeOf(packet) != AddressSubcode)
            {
                continue;
            }
            const auto address = ReadServerAddress(packet);
            ASSERT_TRUE(address.HasValue()) << "conexión " << index;
            ++addresses;
            EXPECT_TRUE(address.Value().host == GameServerHost) << "conexión " << index;
            EXPECT_EQ(address.Value().port, GameServerPort) << "conexión " << index;
        }
    }

    EXPECT_EQ(requests, 72u);
    EXPECT_EQ(selects, 8u);
    EXPECT_EQ(addresses, 8u);
}
} // namespace
