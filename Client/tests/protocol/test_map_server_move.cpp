#include "Network/Xor32Packet.h"
#include "Protocol/Session/MapServerMove.h"

#include "Network/Delivery.h"
#include "Network/Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The map's server change (CL9 milestone 13): the B1 00 that arrives (0x4e5056 to 0x412aa0) and the B1 01 that leaves
// (0x412bb0). The GameServer 0.97 has neither: every byte comes from the client's ASM (*static*). The account and the
// character are made up.
namespace
{
using Client::Network::Delivery;
using Client::Network::Packet;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Protocol::Outgoing;
using Client::Protocol::Session::ClientBuild;
using Client::Protocol::Session::ClientSerial;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::MapServerAuth;
using Client::Protocol::Session::MapServerCodes;
using Client::Protocol::Session::MapServerMove;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::ReadMapServerMove;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Protocol::Session::WriteMapServerAuth;
using Client::Tests::Bytes;
using Client::Tests::BytesOf;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// C1 28 B1 00, the host in 16 bytes, the port (low byte first), two bytes nobody reads and the 16 of the codes.
std::vector<std::byte> MovePacket(std::initializer_list<int> host)
{
    std::vector<std::byte> packet = Bytes({0xc1, 0x28, 0xb1, 0x00});
    std::vector<std::byte> hostBytes = Bytes(host);
    hostBytes.resize(16);
    packet.insert(packet.end(), hostBytes.begin(), hostBytes.end());
    const std::vector<std::byte> rest = Bytes({0xa5, 0xdb, 0xee, 0xff, // 56229 and the two unread
                                               0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, //
                                               0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10});
    packet.insert(packet.end(), rest.begin(), rest.end());
    return packet;
}

MapServerMove Read(std::vector<std::byte> bytes)
{
    auto read = ReadMapServerMove(PacketOf(std::move(bytes)));
    EXPECT_TRUE(read.HasValue());
    return read.HasValue() ? std::move(read).Value() : MapServerMove{};
}

TEST(MapServerMoveTest, ReadsTheHostThePortAndTheCodes)
{
    const MapServerMove move = Read(MovePacket({'1', '0', '.', '0', '.', '0', '.', '7', 0, 'x', 'y'}));
    EXPECT_EQ(move.host, "10.0.0.7");
    EXPECT_TRUE(move.hostEnds);
    EXPECT_EQ(move.port, 56229);
    for (std::size_t i = 0; i < move.codes.size(); ++i)
    {
        EXPECT_EQ(std::to_integer<int>(move.codes.at(i)), static_cast<int>(i + 1)) << i;
    }
}

// A 16-byte host without a 0 runs on into the port and codes, of the same object (0x4c1340 takes it as text).
TEST(MapServerMoveTest, AHostWithoutZeroRunsIntoThePort)
{
    std::vector<std::byte> packet = MovePacket({'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', //
                                                'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p'});
    packet[0x18] = std::byte{0};
    const MapServerMove move = Read(std::move(packet));
    EXPECT_EQ(move.host, std::string("abcdefghijklmnop\xa5\xdb\xee\xff"));
    EXPECT_TRUE(move.hostEnds);
}

// Without any 0 in the 0x24 bytes, the original's read goes out of the object (Q-C1402).
TEST(MapServerMoveTest, NoZeroInThe24BytesLeavesTheHostOpen)
{
    std::vector<std::byte> packet = MovePacket({'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', //
                                                'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p'});
    EXPECT_FALSE(Read(std::move(packet)).hostEnds);
}

TEST(MapServerMoveTest, ShortOrOtherSubcodeIsRejected)
{
    std::vector<std::byte> shortPacket = MovePacket({'h', 0});
    shortPacket.pop_back();
    shortPacket[1] = std::byte{0x27};
    EXPECT_EQ(ErrorOf(ReadMapServerMove(PacketOf(std::move(shortPacket)))), ProtocolError::TooShort);

    std::vector<std::byte> other = MovePacket({'h', 0});
    other[3] = std::byte{0x01};
    EXPECT_EQ(ErrorOf(ReadMapServerMove(PacketOf(std::move(other)))), ProtocolError::WrongPacket);

    EXPECT_EQ(ErrorOf(ReadMapServerMove(PacketOf(Bytes({0xc1, 3, 0xb1})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadMapServerMove(PacketOf(Bytes({0xc1, 4, 0xb2, 0})))), ProtocolError::WrongPacket);
}

// In a C2 the subcode is pkt[4], which is also the host's first byte: only an empty host passes.
TEST(MapServerMoveTest, InAC2TheSubcodeIsTheFirstHostByte)
{
    std::vector<std::byte> packet = MovePacket({0});
    packet.insert(packet.begin() + 1, std::byte{0});
    packet[2] = std::byte{0x29};
    packet[3] = std::byte{0xb1};
    packet[4] = std::byte{0x00};
    packet[0] = std::byte{0xc2};
    const MapServerMove move = Read(std::move(packet));
    EXPECT_EQ(move.host, "");
    // The port sits one byte further back: pkt+0x14 and pkt+0x15 of the C2.
    EXPECT_EQ(move.port, 0xa500);
}

// B1 01 (0x412bb0): C1 45 B1 01, the account with the XOR3 over its 12 bytes, the name without it, the codes, the tick
// low byte first, the version and the serial; with the XOR32 and to encrypt as a C3.
TEST(MapServerMoveTest, WritesTheAuthWithEachFieldAtItsOffset)
{
    MapServerCodes codes{};
    for (std::size_t i = 0; i < codes.size(); ++i)
    {
        codes.at(i) = static_cast<std::byte>(0xf0 + i);
    }
    auto written =
        WriteMapServerAuth({.account = "cuenta7", .character = "Halcon", .codes = codes, .tick = 0x0a0b0c0d});
    ASSERT_TRUE(written.HasValue());
    const Outgoing auth = std::move(written).Value();
    EXPECT_EQ(auth.delivery, Delivery::Encrypted);
    const Packet plain = Xor32Decode(auth.packet);
    const std::span<const std::byte> bytes = plain.Bytes();
    ASSERT_EQ(bytes.size(), 0x45u);
    EXPECT_TRUE(SameBytes(bytes.first(4), Bytes({0xc1, 0x45, 0xb1, 0x01})));
    // "cuenta7" and five 0s, with FC CF AB.
    EXPECT_TRUE(SameBytes(bytes.subspan(4, 12), Bytes({'c' ^ 0xfc, 'u' ^ 0xcf, 'e' ^ 0xab, 'n' ^ 0xfc, 't' ^ 0xcf,
                                                       'a' ^ 0xab, '7' ^ 0xfc, 0xcf, 0xab, 0xfc, 0xcf, 0xab})));
    EXPECT_TRUE(SameBytes(bytes.subspan(16, 12), Bytes({'H', 'a', 'l', 'c', 'o', 'n', 0, 0, 0, 0, 0, 0})));
    EXPECT_TRUE(SameBytes(bytes.subspan(28, 16), codes));
    EXPECT_TRUE(SameBytes(bytes.subspan(44, 4), Bytes({0x0d, 0x0c, 0x0b, 0x0a})));
    EXPECT_TRUE(SameBytes(bytes.subspan(48, 5), BytesOf(ClientVersion)));
    EXPECT_TRUE(SameBytes(bytes.subspan(53, 16), BytesOf(ClientSerial)));
}

// ADR 0039: the B1 01 carries the same build as the login.
TEST(MapServerMoveTest, TheAuthCarriesTheBuildItIsGiven)
{
    const ClientBuild build{.version = PaddedText<VersionSize>("09908"),
                            .serial = PaddedText<SerialSize>("0123456789ABCDEF")};

    auto written = WriteMapServerAuth({.account = "cuenta7", .character = "Halcon", .build = build});

    ASSERT_TRUE(written.HasValue());
    const Packet plain = Xor32Decode(std::move(written).Value().packet);
    EXPECT_TRUE(SameBytes(plain.Bytes().subspan(48, 5), BytesOf("09908")));
    EXPECT_TRUE(SameBytes(plain.Bytes().subspan(53, 16), BytesOf("0123456789ABCDEF")));
}

// 0x412c1e cuts the name at 10; an account longer than 10 does not fit in its 12 without overwriting the stack.
TEST(MapServerMoveTest, CutsTheNameAtTenAndRejectsALongAccount)
{
    auto written = WriteMapServerAuth({.account = "abcdefghij", .character = "Nombrelargo1"});
    ASSERT_TRUE(written.HasValue());
    const Packet plain = Xor32Decode(std::move(written).Value().packet);
    EXPECT_TRUE(
        SameBytes(plain.Bytes().subspan(16, 12), Bytes({'N', 'o', 'm', 'b', 'r', 'e', 'l', 'a', 'r', 'g', 0, 0})));

    EXPECT_EQ(ErrorOf(WriteMapServerAuth({.account = "abcdefghijk", .character = "Halcon"})),
              ProtocolError::FieldTooLong);
}
} // namespace
