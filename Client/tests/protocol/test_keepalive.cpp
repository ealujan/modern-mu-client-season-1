#include "Network/Xor32Packet.h"
#include "Protocol/Session/Keepalive.h"

#include "Network/Delivery.h"
#include "Network/EncryptedPacket.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/ProtocolError.h"
#include "Protocol/Outgoing.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/Packets.h"
#include "support/MuClientNetFixtures.h"
#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"
#include "support/SimpleModulusKeys.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

// Client::Protocol::Session, the 0E keepalive: the speeds' adjustment and mu-client's five fixtures.
namespace
{
using Client::Network::Delivery;
using Client::Network::EncryptPacket;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::Xor32Decode;
using Client::Protocol::Outgoing;
using Client::Protocol::Session::KeepaliveAdjust20;
using Client::Protocol::Session::KeepaliveAdjust25;
using Client::Protocol::Session::KeepaliveSpeed;
using Client::Protocol::Session::WriteKeepalive;
using Client::Tests::Adjust25WrapTick;
using Client::Tests::Bytes;
using Client::Tests::FixtureTick;
using Client::Tests::IdentityPair;
using Client::Tests::KeyPair;
using Client::Tests::SameBytes;

using ByteVector = std::vector<std::byte>;

// Without the adjustment bits, the speed goes as it is.
constexpr std::uint8_t NoAdjust = 0x00;

// Los dos bits: gana KeepaliveAdjust20.
constexpr std::uint8_t BothAdjusts = KeepaliveAdjust20 | KeepaliveAdjust25;

// The bits as mu-client's fixture generator writes them (gen_net_send_fixtures.py), not the constants: if
// KeepaliveAdjust20 or KeepaliveAdjust25 changed bits, they fail.
constexpr std::uint8_t MuClientAdjust20 = 0x01;
constexpr std::uint8_t MuClientAdjust25 = 0x08;
constexpr std::uint8_t MuClientBothAdjusts = 0x09;

// The other six bits, without 0x01 or 0x08, also as a number.
constexpr std::uint8_t NeitherAdjust = 0xF6;

// Serials that already sent `sent` packets: the next goes out with that serial.
PacketSerials HavingSent(int sent)
{
    PacketSerials serials;
    for (int k = 0; k < sent; ++k)
    {
        [[maybe_unused]] const std::uint8_t serial = serials.TakeSend();
    }
    return serials;
}

// Bit 0x01 subtracts 20, 0x08 subtracts 25, and with both 20 wins (0x4bee60 checks 0x01 first).
TEST(KeepaliveTest, AdjustsTheSpeedWithTheBitsOfTheCharacter)
{
    EXPECT_EQ(KeepaliveSpeed(40, NoAdjust), 40);
    EXPECT_EQ(KeepaliveSpeed(40, MuClientAdjust20), 20);
    EXPECT_EQ(KeepaliveSpeed(40, MuClientAdjust25), 15);
    EXPECT_EQ(KeepaliveSpeed(40, MuClientBothAdjusts), 20);
    EXPECT_EQ(KeepaliveSpeed(40, NeitherAdjust), 40);
}

// The other six bits change nothing, alone or with one of the two.
TEST(KeepaliveTest, TheOtherBitsDoNotAdjust)
{
    constexpr std::uint8_t Others = static_cast<std::uint8_t>(0xFF ^ BothAdjusts);

    EXPECT_EQ(KeepaliveSpeed(0x0328, Others), 0x0328);
    EXPECT_EQ(KeepaliveSpeed(0x0328, static_cast<std::uint8_t>(Others | KeepaliveAdjust25)), 0x0328 - 25);
    EXPECT_EQ(KeepaliveSpeed(0x0328, static_cast<std::uint8_t>(Others | KeepaliveAdjust20)), 0x0328 - 20);
}

// The subtraction wraps in 16 bits, like the original's WORD: 3 - 25 is 0xFFEA, and 20 - 20, 0.
TEST(KeepaliveTest, TheAdjustmentWrapsIn16Bits)
{
    EXPECT_EQ(KeepaliveSpeed(3, KeepaliveAdjust25), 0xFFEA);
    EXPECT_EQ(KeepaliveSpeed(19, KeepaliveAdjust20), 0xFFFF);
    EXPECT_EQ(KeepaliveSpeed(20, KeepaliveAdjust20), 0);
    EXPECT_EQ(KeepaliveSpeed(0xFFFF, KeepaliveAdjust25), 0xFFFF - 25);
}

// A mu-client fixture: what the character had, how it goes out with its XOR32 and how encrypted.
struct KeepaliveFixture
{
    std::string_view name;
    std::uint32_t tick = 0;
    std::uint16_t attackSpeed = 0;
    std::uint16_t magicSpeed = 0;
    std::uint8_t characterFlags = 0;
    int serial = 0;
    std::byte padding{};
    ByteVector plain;
    ByteVector encrypted;
};

// The five, with the generator's bits and KeepaliveSpeed's adjustment, encrypted with the identity key.
TEST(KeepaliveTest, WritesTheFiveKeepalivesOfMuClient)
{
    const std::vector<KeepaliveFixture> fixtures{
        {"RAW", FixtureTick, 0x0017, 0x0016, NoAdjust, 0, std::byte{0}, Client::Tests::KeepaliveRawPlain(),
         Client::Tests::KeepaliveRawC3Serial0()},
        {"ADJUST20", FixtureTick, 40, 50, MuClientAdjust20, 0, std::byte{0}, Client::Tests::KeepaliveAdjust20Plain(),
         Client::Tests::KeepaliveAdjust20C3Serial0()},
        {"ADJUST25_WRAP", Adjust25WrapTick, 3, 2, MuClientAdjust25, 0, std::byte{0},
         Client::Tests::KeepaliveAdjust25WrapPlain(), Client::Tests::KeepaliveAdjust25WrapC3Serial0()},
        {"ADJUST20_PRIORITY", FixtureTick, 40, 50, MuClientBothAdjusts, 0, std::byte{0},
         Client::Tests::KeepaliveAdjust20Plain(), Client::Tests::KeepaliveAdjust20C3Serial0()},
        {"HIGH_Y", FixtureTick, 0x0017, 0x1234, NoAdjust, 255, std::byte{0xA5}, Client::Tests::KeepaliveHighYPlain(),
         Client::Tests::KeepaliveHighYC3SerialFFRandA5()},
    };
    const KeyPair identity = IdentityPair();

    for (const KeepaliveFixture& fixture : fixtures)
    {
        const Outgoing keepalive =
            WriteKeepalive({fixture.tick, KeepaliveSpeed(fixture.attackSpeed, fixture.characterFlags),
                            KeepaliveSpeed(fixture.magicSpeed, fixture.characterFlags)});
        PacketSerials serials = HavingSent(fixture.serial);
        const auto encrypted = EncryptPacket(keepalive.packet, identity.encryption, serials, fixture.padding);

        EXPECT_EQ(keepalive.delivery, Delivery::Encrypted) << fixture.name;
        EXPECT_TRUE(SameBytes(keepalive.packet.Bytes(), fixture.plain)) << fixture.name;
        ASSERT_TRUE(encrypted.HasValue()) << fixture.name;
        EXPECT_TRUE(SameBytes(encrypted.Value().Bytes(), fixture.encrypted)) << fixture.name;
    }
}

// Without the XOR32: C1 0C 0E 00, the tick at +4 and the speeds at +8 and +10, all little-endian, where the GameServer
// reads them.
TEST(KeepaliveTest, PutsEachFieldAtItsOffset)
{
    const Packet plain = Xor32Decode(WriteKeepalive({0xA0B0C0D0, 0x0328, 0x0268}).packet);

    EXPECT_TRUE(
        SameBytes(plain.Bytes(), Bytes({0xC1, 0x0C, 0x0E, 0x00, 0xD0, 0xC0, 0xB0, 0xA0, 0x28, 0x03, 0x68, 0x02})));
}

// 0x4e465b → 0x4d5910: the 71 reads nothing past its opcode, and its answer is the same C1 03 71, in clear and without
// the XOR32.
TEST(KeepaliveTest, ThePingIsAnsweredWithItsOwnThreeBytesInClear)
{
    using Client::Protocol::Session::ReadPing;
    EXPECT_TRUE(ReadPing(Client::Tests::PacketOf(Bytes({0xC1, 0x03, 0x71}))).HasValue());
    EXPECT_TRUE(ReadPing(Client::Tests::PacketOf(Bytes({0xC1, 0x05, 0x71, 0x12, 0x34}))).HasValue());
    EXPECT_EQ(Client::Tests::ErrorOf(ReadPing(Client::Tests::PacketOf(Bytes({0xC1, 0x03, 0x73})))),
              Client::Network::ProtocolError::WrongPacket);

    const Outgoing reply = Client::Protocol::Session::WritePingReply();
    EXPECT_EQ(reply.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(reply.packet.Bytes(), Bytes({0xC1, 0x03, 0x71})));
}
} // namespace
