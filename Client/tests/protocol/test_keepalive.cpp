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

// Client::Protocol::Session, el keepalive 0E: el ajuste de las velocidades y los cinco fixtures
// de mu-client.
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

// Sin los bits de ajuste, la velocidad va como está.
constexpr std::uint8_t NoAdjust = 0x00;

// Los dos bits: gana KeepaliveAdjust20.
constexpr std::uint8_t BothAdjusts = KeepaliveAdjust20 | KeepaliveAdjust25;

// Los bits como los escribe el generador de los fixtures de mu-client (gen_net_send_fixtures.py), y
// no con las constantes: si KeepaliveAdjust20 o KeepaliveAdjust25 cambiaran de bit, fallan.
constexpr std::uint8_t MuClientAdjust20 = 0x01;
constexpr std::uint8_t MuClientAdjust25 = 0x08;
constexpr std::uint8_t MuClientBothAdjusts = 0x09;

// Los otros seis bits, sin el 0x01 ni el 0x08, también como número.
constexpr std::uint8_t NeitherAdjust = 0xF6;

// Unos seriales que ya mandaron `sent` paquetes: el próximo sale con ese serial.
PacketSerials HavingSent(int sent)
{
    PacketSerials serials;
    for (int k = 0; k < sent; ++k)
    {
        [[maybe_unused]] const std::uint8_t serial = serials.TakeSend();
    }
    return serials;
}

// Con el bit 0x01 resta 20, con el 0x08 resta 25, y con los dos gana el de 20 (0x4bee60 mira
// primero el 0x01).
TEST(KeepaliveTest, AdjustsTheSpeedWithTheBitsOfTheCharacter)
{
    EXPECT_EQ(KeepaliveSpeed(40, NoAdjust), 40);
    EXPECT_EQ(KeepaliveSpeed(40, MuClientAdjust20), 20);
    EXPECT_EQ(KeepaliveSpeed(40, MuClientAdjust25), 15);
    EXPECT_EQ(KeepaliveSpeed(40, MuClientBothAdjusts), 20);
    EXPECT_EQ(KeepaliveSpeed(40, NeitherAdjust), 40);
}

// Los otros seis bits no cambian nada, ni solos ni con uno de los dos.
TEST(KeepaliveTest, TheOtherBitsDoNotAdjust)
{
    constexpr std::uint8_t Others = static_cast<std::uint8_t>(0xFF ^ BothAdjusts);

    EXPECT_EQ(KeepaliveSpeed(0x0328, Others), 0x0328);
    EXPECT_EQ(KeepaliveSpeed(0x0328, static_cast<std::uint8_t>(Others | KeepaliveAdjust25)), 0x0328 - 25);
    EXPECT_EQ(KeepaliveSpeed(0x0328, static_cast<std::uint8_t>(Others | KeepaliveAdjust20)), 0x0328 - 20);
}

// La resta da la vuelta en 16 bits, como el WORD del original: 3 - 25 es 0xFFEA, y 20 - 20, 0.
TEST(KeepaliveTest, TheAdjustmentWrapsIn16Bits)
{
    EXPECT_EQ(KeepaliveSpeed(3, KeepaliveAdjust25), 0xFFEA);
    EXPECT_EQ(KeepaliveSpeed(19, KeepaliveAdjust20), 0xFFFF);
    EXPECT_EQ(KeepaliveSpeed(20, KeepaliveAdjust20), 0);
    EXPECT_EQ(KeepaliveSpeed(0xFFFF, KeepaliveAdjust25), 0xFFFF - 25);
}

// Un fixture de mu-client: lo que tenía el personaje, cómo sale con su XOR32 y cómo sale cifrado.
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

// Los cinco, con los bits del generador y el ajuste de KeepaliveSpeed, cifrados con la clave
// identidad.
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

// Sin el XOR32: C1 0C 0E 00, el tick en +4 y las velocidades en +8 y +10, todo en little-endian,
// donde las lee el GameServer.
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
