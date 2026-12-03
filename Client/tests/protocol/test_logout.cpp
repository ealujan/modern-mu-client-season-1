#include "Network/Xor32Packet.h"
#include "Protocol/Session/Logout.h"

#include "Network/Delivery.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

// Client::Protocol::Session, the logout: the F1 02 reply the GameServer sends (04, "El flujo de conexión"; Q-C106).
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Protocol::Outgoing;
using Client::Protocol::Session::LogoutQuitsTheGame;
using Client::Protocol::Session::LogoutReturnsToSelection;
using Client::Protocol::Session::LogoutReturnsToServerList;
using Client::Protocol::Session::ReadLogoutResult;
using Client::Protocol::Session::WriteClearLogoutReport;
using Client::Protocol::Session::WriteLogoutRequest;
using Client::Protocol::Session::WriteWindowClose;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// The result comes out as it arrived: 0 is the one that closes the game, and 1, 2 and any other read the same, because
// what to do with each is the session's (0x4c2710 jumps on the value).
TEST(LogoutTest, ReadsTheLogoutResult)
{
    const auto quit = ReadLogoutResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x02, 0x00})));
    const auto select = ReadLogoutResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x02, 0x01})));
    const auto other = ReadLogoutResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x02, 0x07})));

    ASSERT_TRUE(quit.HasValue());
    EXPECT_EQ(quit.Value(), LogoutQuitsTheGame);
    ASSERT_TRUE(select.HasValue());
    EXPECT_EQ(select.Value(), LogoutReturnsToSelection);
    ASSERT_TRUE(other.HasValue());
    EXPECT_EQ(other.Value(), 7);
}

// What follows the result is not looked at, as in the F1 01 (Q-C42).
TEST(LogoutTest, ALogoutResultWithTrailingBytesIsReadTheSame)
{
    const auto result = ReadLogoutResult(PacketOf(Bytes({0xC1, 0x06, 0xF1, 0x02, 0x00, 0x01})));

    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), LogoutQuitsTheGame);
}

// Without the result it is TooShort (the original reads pkt[4] anyway, from its buffer), and another F1 or another
// opcode, WrongPacket.
TEST(LogoutTest, OnlyAWholeF102IsALogoutResult)
{
    EXPECT_EQ(ErrorOf(ReadLogoutResult(PacketOf(Bytes({0xC1, 0x04, 0xF1, 0x02})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadLogoutResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x00})))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadLogoutResult(PacketOf(Bytes({0xC1, 0x05, 0xF3, 0x02, 0x00})))), ProtocolError::WrongPacket);
}

// 0x4c2f64..0x4c35dd: a 1 that arrives unencrypted is answered with the F1 03 00 F1, to encrypt (Q-C211).
TEST(LogoutTest, WritesTheClearLogoutReport)
{
    const Outgoing report = WriteClearLogoutReport();

    EXPECT_EQ(report.delivery, Delivery::Encrypted);
    const Client::Network::Packet clear = Client::Network::Xor32Decode(report.packet);
    EXPECT_TRUE(SameBytes(clear.Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF1})));
}

// 0x647f60: the Esc window's request, C1 05 F1 02 and the kind, with the XOR32 and to encrypt (CL8, milestone 8).
TEST(LogoutTest, WritesTheLogoutRequest)
{
    const Outgoing request = WriteLogoutRequest(LogoutReturnsToServerList);

    EXPECT_EQ(request.delivery, Delivery::Encrypted);
    const Client::Network::Packet clear = Client::Network::Xor32Decode(request.packet);
    EXPECT_TRUE(SameBytes(clear.Bytes(), Bytes({0xC1, 0x05, 0xF1, 0x02, 0x02})));
}

// 0x419900 and 0x4499b0: three bytes in clear, with nothing that takes the XOR32 (Q-C214).
TEST(LogoutTest, WritesTheWindowClose)
{
    const Outgoing close = WriteWindowClose();

    EXPECT_EQ(close.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(close.packet.Bytes(), Bytes({0xC1, 0x03, 0x31})));
}
} // namespace
