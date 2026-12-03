#include "Network/Connection.h"

#include "Crypto/SimpleModulus.h"
#include "Network/EncryptedPacket.h"
#include "Network/IdentityObfuscation.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"

#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"
#include "support/WireCapture.h"
#include "support/WirePackets.h"
#include "test_golden_connection_support.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

// Client::Network::Connection against the lab's wire (support/WireCapture.h, MU_CLIENT_WIRE_DIR) and the client's real
// keys, Enc1.dat and Dec2.dat (CL4.4, PR A). What the GameServer answered, read by a FakeSocket with the wire's reads,
// comes out decrypted as DecryptPacket and FoxAnti's BeforeDispatch give it. What the original client sent, decrypted
// with the server's Dec1.dat and sent again Encrypted, comes out with the wire's bytes but the last block, which
// carries the padding. Each test uses one Connection and reopens it for each connection of the log: the serials go back
// to 0 on each Open. The wire carries the player's login: these tests count packets and compare with
// SameBytesWithoutValues. No message prints a byte of the wire or of the decrypted data, nor a log warning, which gives
// the opcode.
namespace
{
using Client::Crypto::CipherBlockSize;
using Client::Crypto::DecryptionKey;
using Client::Network::Connection;
using Client::Network::DecryptPacket;
using Client::Network::Event;
using Client::Network::IdentityObfuscation;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::SerialCheck;
using Client::Tests::CutPackets;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::WireDirection;
using Client::Tests::GoldenConnectionSupport::GameServerPort;
using Client::Tests::GoldenConnectionSupport::GoldenConnection;
using Client::Tests::GoldenConnectionSupport::Keys;
using Client::Tests::GoldenConnectionSupport::PaddingSeed;
using Client::Tests::GoldenConnectionSupport::Resent;
using Client::Tests::GoldenConnectionSupport::Where;

// Each `mine` against its `wire`: the same bytes but the last block, the padding's, and, decrypted with `server`, the
// same `plain`, with the serials in order from 0.
void ExpectLikeTheWire(const Resent& resent, const DecryptionKey& server, std::size_t index)
{
    ASSERT_EQ(resent.mine.size(), resent.wire.size()) << "conexión " << index;
    PacketSerials serverSerials;
    for (std::size_t packet = 0; packet < resent.wire.size(); ++packet)
    {
        const std::span<const std::byte> mine = resent.mine[packet].Bytes();
        const std::span<const std::byte> wire = resent.wire[packet].Bytes();
        ASSERT_EQ(mine.size(), wire.size()) << Where(index, packet);
        const std::size_t beforeLast = wire.size() - CipherBlockSize;
        EXPECT_TRUE(SameBytesWithoutValues(mine.first(beforeLast), wire.first(beforeLast))) << Where(index, packet);
        const auto again = DecryptPacket(resent.mine[packet], server, serverSerials);
        ASSERT_TRUE(again.HasValue()) << Where(index, packet);
        EXPECT_EQ(again.Value().serial, SerialCheck::InOrder) << Where(index, packet);
        EXPECT_TRUE(SameBytesWithoutValues(again.Value().packet.Bytes(), resent.plain[packet].Bytes()))
            << Where(index, packet);
    }
}

// The 183 C3s the original client sent in its 8 GameServer connections, decrypted with Dec1.dat and sent again by the
// Connection, Encrypted and without obfuscation (the decrypted data already has FoxAnti's BeforeEncrypt). They go out
// with Enc1.dat and the original's serial, from 0 on each Open: the header and the blocks but the last are the wire's.
// The last carries the padding, which the original takes from rand(), followed by its stack; decrypted with Dec1.dat
// the packet is the same, with the serial in order.
TEST_F(GoldenConnection, EncryptsLikeTheClient)
{
    if (!m_keys)
    {
        FAIL() << "SetUp no cargó las claves";
    }
    const Keys& keys = *m_keys;
    Connection connection(m_socket, IdentityObfuscation::Shared(), m_clock, m_log, PaddingSeed);
    std::size_t total = 0;

    for (std::size_t index = 0; index < m_connections.size(); ++index)
    {
        if (m_connections[index].port != GameServerPort)
        {
            continue;
        }
        const std::vector<Packet> sent = CutPackets(m_connections[index].Reads(WireDirection::ClientToServer), index);
        ASSERT_NO_FATAL_FAILURE(OpenTheGameServer(connection, keys.client, index));
        Resent resent;
        ASSERT_NO_FATAL_FAILURE(ResendEncrypted(connection, sent, keys.server, index, resent));
        ASSERT_NO_FATAL_FAILURE(ExpectLikeTheWire(resent, keys.server, index));
        total += resent.wire.size();
    }
    EXPECT_EQ(total, 183u);
    EXPECT_EQ(WarningCount(), 0u);
}
} // namespace
