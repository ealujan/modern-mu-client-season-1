#include "Protocol/Session/Hello.h"

#include "Protocol/Session/BuildConstants.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

// Client::Protocol::Session::ReadServerHello: the GameServer's F1 00 hello.
namespace
{
using Client::Network::ProtocolError;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::HelloAccepted;
using Client::Protocol::Session::ReadServerHello;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;

// A hello's version, as text to compare it.
std::string_view VersionOf(const Client::Protocol::Session::ServerHello& hello)
{
    return {hello.version.data(), hello.version.size()};
}

// CL2.5's step 1, by hand, field by field:
//   C1     the type: a C1, with a one-byte size, unencrypted;
//   0C     the whole packet's size, header included: 12 bytes, all there are;
//   F1     the opcode, the GameServer connection's, which has a subcode;
//   00     the subcode, pkt[3] in a C1: 00 is the hello;
//   01     the result: 1 accepts the connection (with another, 0x4c1e20 shows "Connectting error");
//   00 05  the player's index, big-endian: 0x4c1e20 computes pkt[5] * 0x100 + pkt[6], 0 * 256 + 5 = 5.
//          Read little-endian, like the client's integers, it would be 0x0500, 1,280;
//   31 30 32 30 39  the version, ASCII without \0: "10209", this build's. 0x4c1e20 compares it byte
//          by byte with its own, stored at 0x6c8284 with each byte plus its index plus 1.
TEST(HelloTest, ReadsTheHelloDecodedByHand)
{
    const auto hello =
        ReadServerHello(PacketOf(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x01, 0x00, 0x05, 0x31, 0x30, 0x32, 0x30, 0x39})));

    ASSERT_TRUE(hello.HasValue());
    EXPECT_EQ(hello.Value().result, HelloAccepted);
    EXPECT_EQ(hello.Value().playerIndex, 5);
    EXPECT_EQ(VersionOf(hello.Value()), "10209");
    EXPECT_EQ(VersionOf(hello.Value()), ClientVersion);
}

// With both index bytes non-zero the whole order shows: 12 C0 is 0x12C0, 4,800.
TEST(HelloTest, ThePlayerIndexIsBigEndian)
{
    const auto hello =
        ReadServerHello(PacketOf(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x01, 0x12, 0xC0, 0x30, 0x39, 0x39, 0x30, 0x38})));

    ASSERT_TRUE(hello.HasValue());
    EXPECT_EQ(hello.Value().playerIndex, 0x12C0);
    EXPECT_EQ(VersionOf(hello.Value()), "09908");
}

// A refusing result reads as is, not turned into 0: what to do with it is the caller's (CL4).
TEST(HelloTest, ReadsAResultThatIsNotAccepted)
{
    const auto hello =
        ReadServerHello(PacketOf(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x00, 0x00, 0x00, 0x31, 0x30, 0x32, 0x30, 0x39})));
    const auto two =
        ReadServerHello(PacketOf(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x02, 0x00, 0x00, 0x31, 0x30, 0x32, 0x30, 0x39})));

    ASSERT_TRUE(hello.HasValue());
    EXPECT_EQ(hello.Value().result, 0);
    ASSERT_TRUE(two.HasValue());
    EXPECT_EQ(two.Value().result, 2);
}

// Without the whole version it is TooShort; with one byte more it reads, and the extra is not read.
TEST(HelloTest, AHelloWithoutItsWholeVersionIsTooShort)
{
    std::vector<std::byte> hello = Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x01, 0x00, 0x05, 0x31, 0x30, 0x32, 0x30, 0x39});
    std::vector<std::byte> longer = hello;
    longer.push_back(std::byte{0x00});
    longer[1] = static_cast<std::byte>(longer.size());
    hello.pop_back();
    hello[1] = static_cast<std::byte>(hello.size());

    EXPECT_EQ(ErrorOf(ReadServerHello(PacketOf(hello))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadServerHello(PacketOf(Bytes({0xC1, 0x04, 0xF1, 0x00})))), ProtocolError::TooShort);
    EXPECT_TRUE(ReadServerHello(PacketOf(longer)).HasValue());
}

// The version is five bytes, NUL or high bits too; it is not a string and does not include the tail.
TEST(HelloTest, PreservesEveryVersionByteAndIgnoresATrailingByte)
{
    const auto exact =
        ReadServerHello(PacketOf(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x02, 0x34, 0xA0, 0x00, 0x7F, 0x80, 0xFF, 0x39})));
    const auto withTail = ReadServerHello(
        PacketOf(Bytes({0xC1, 0x0D, 0xF1, 0x00, 0x02, 0x34, 0xA0, 0x00, 0x7F, 0x80, 0xFF, 0x39, 0xA5})));
    ASSERT_TRUE(exact.HasValue());
    ASSERT_TRUE(withTail.HasValue());
    EXPECT_EQ(exact.Value().result, 2);
    EXPECT_EQ(withTail.Value().result, 2);
    EXPECT_EQ(exact.Value().playerIndex, 0x34A0);
    EXPECT_EQ(withTail.Value().playerIndex, 0x34A0);
    constexpr std::array<unsigned char, Client::Protocol::Session::VersionSize> expected{0x00, 0x7F, 0x80, 0xFF, 0x39};
    for (std::size_t index = 0; index < expected.size(); ++index)
    {
        EXPECT_EQ(static_cast<unsigned char>(exact.Value().version[index]), expected[index]);
        EXPECT_EQ(static_cast<unsigned char>(withTail.Value().version[index]), expected[index]);
    }
}

// The hello is a C1 F1 00: the login reply (F1 01) or an F3 00 are not.
TEST(HelloTest, AnotherPacketIsNotAHello)
{
    EXPECT_EQ(ErrorOf(ReadServerHello(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01})))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadServerHello(
                  PacketOf(Bytes({0xC1, 0x0C, 0xF3, 0x00, 0x01, 0x00, 0x05, 0x31, 0x30, 0x32, 0x30, 0x39})))),
              ProtocolError::WrongPacket);
}
} // namespace
