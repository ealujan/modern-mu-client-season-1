#include "Crypto/SimpleModulus.h"
#include "Network/EncryptedPacket.h"
#include "Network/IdentityObfuscation.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"

#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"
#include "support/WireCapture.h"
#include "test_golden_encrypted_packet_support.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// DecryptPacket and EncryptPacket against the lab's wire (support/WireCapture.h, MU_CLIENT_WIRE_DIR) and the real keys:
// the original client's C3s decrypt with the server's Dec1.dat, and the GameServer's C3/C4 replies with the client's
// Dec2.dat. Each packet is cut with the PacketReader (support/WirePackets.h's CutPackets), the GameServer's with
// FoxAnti's 0xAA: c3c4_reference.py's --golden only looks at each segment's first. DecryptPacket's output is compared
// with the blocks decrypted one by one with DecryptBlock, and the client's is encrypted again with EncryptPacket. The
// wire carries the player's login: these tests count packets and compare with SameBytesWithoutValues. No message prints
// a byte of the wire or of the decrypted data.
namespace
{
using Client::Crypto::CipherBlockSize;
using Client::Crypto::DecryptedBlock;
using Client::Crypto::DecryptionKey;
using Client::Crypto::EncryptionKey;
using Client::Crypto::PlainBlockSize;
using Client::Network::EncryptPacket;
using Client::Network::IdentityObfuscation;
using Client::Network::PacketSerials;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::WireDirection;
using Client::Tests::GoldenEncryptedPacketSupport::CountOf;
using Client::Tests::GoldenEncryptedPacketSupport::DecryptBlocks;
using Client::Tests::GoldenEncryptedPacketSupport::DecryptedCounts;
using Client::Tests::GoldenEncryptedPacketSupport::ExpectSameAsItsBlocks;
using Client::Tests::GoldenEncryptedPacketSupport::GoldenEncryptedPacket;
using Client::Tests::GoldenEncryptedPacketSupport::Where;
using Client::Tests::GoldenEncryptedPacketSupport::WirePacket;

// The padding the original put: the byte after the payload in the last block. With the block full there is none, and
// passing one changes nothing.
std::byte PaddingOf(const DecryptedBlock& last)
{
    return last.usefulSize < PlainBlockSize ? last.bytes[last.usefulSize] : std::byte{};
}

// Whether what follows the padding in the last block, which the original takes from its stack, is zero, as
// EncryptPacket sets it.
bool IsZeroAfterThePadding(const DecryptedBlock& last)
{
    const std::size_t afterPadding = std::min<std::size_t>(last.usefulSize + std::size_t{1}, PlainBlockSize);
    return std::ranges::all_of(std::span(last.bytes).subspan(afterPadding),
                               [](std::byte value) { return value == std::byte{0}; });
}

// `packet`'s C1 encrypted again with EncryptPacket and the original's padding, against the wire: the header and the
// blocks but the last equal, and the last equal exactly when the original left zeroes after the padding. Returns
// whether it matched whole.
bool ExpectEncryptedAgainLikeTheWire(const WirePacket& packet, const DecryptedBlock& last,
                                     const EncryptionKey& encryption, PacketSerials& serials)
{
    const std::string where = Where(packet.connection, packet.index);
    const auto again = EncryptPacket(*packet.plain, encryption, serials, PaddingOf(last));
    if (!again.HasValue())
    {
        ADD_FAILURE() << where << ": EncryptPacket falla con " << testing::PrintToString(again.Error());
        return false;
    }
    const std::span<const std::byte> mine = again.Value().Bytes();
    const std::span<const std::byte> wire = packet.encrypted.Bytes();
    if (mine.size() != wire.size())
    {
        ADD_FAILURE() << where << ": mide " << mine.size() << " bytes y en el cable " << wire.size();
        return false;
    }
    const std::size_t beforeLast = wire.size() - CipherBlockSize;
    const testing::AssertionResult sameBefore = SameBytesWithoutValues(mine.first(beforeLast), wire.first(beforeLast));
    const testing::AssertionResult sameLast =
        SameBytesWithoutValues(mine.last(CipherBlockSize), wire.last(CipherBlockSize));
    EXPECT_TRUE(sameBefore) << where;
    EXPECT_EQ(static_cast<bool>(sameLast), IsZeroAfterThePadding(last)) << where << ": el último bloque";
    return sameBefore && sameLast;
}

// The 183 C3s the original client sent the GameServer in its 8 connections: the checksum right, the serial from 0 and
// +1 in each connection, the rebuilt C1 equal to the blocks' payload, and the blocks, encrypted again with the client's
// Enc1.dat, the same bytes.
TEST_F(GoldenEncryptedPacket, DecryptsWhatTheClientSent)
{
    const std::vector<WirePacket> sent =
        DecryptAll(WireDirection::ClientToServer, IdentityObfuscation::Shared(), *m_dec1);

    ExpectSameAsItsBlocks(sent, *m_dec1, *m_enc1);
    const DecryptedCounts counts = CountOf(sent);
    EXPECT_EQ(counts.c3, 183u);
    EXPECT_EQ(counts.c4, 0u);
    EXPECT_EQ(counts.connections, 8u);
}

// The client's 183 C3s, decrypted with DecryptPacket and encrypted again with EncryptPacket, with Enc1.dat,
// per-connection serials from 0 and the original's byte as padding: the header and all blocks but the last give the
// same bytes. After the padding the original leaves its stack and EncryptPacket zeroes: the last block matches exactly
// when the stack had zeroes, and the whole packet in 110 of the 183.
TEST_F(GoldenEncryptedPacket, EncryptPacketGivesWhatTheClientSent)
{
    const std::vector<WirePacket> sent =
        DecryptAll(WireDirection::ClientToServer, IdentityObfuscation::Shared(), *m_dec1);
    PacketSerials serials;
    std::size_t whole = 0;

    for (const WirePacket& packet : sent)
    {
        if (packet.index == 0)
        {
            serials.Reset(); // each connection starts at 0, as 0x4c1340 on connecting to the GameServer
        }
        const auto blocks = DecryptBlocks(packet.encrypted, *m_dec1);
        if (!packet.plain || !blocks || blocks->empty())
        {
            ADD_FAILURE() << Where(packet.connection, packet.index) << ": no descifra";
            [[maybe_unused]] const std::uint8_t skipped = serials.TakeSend();
            continue;
        }
        if (ExpectEncryptedAgainLikeTheWire(packet, blocks->back(), *m_enc1, serials))
        {
            ++whole;
        }
    }
    EXPECT_EQ(sent.size(), 183u);
    EXPECT_EQ(whole, 110u);
}
} // namespace
