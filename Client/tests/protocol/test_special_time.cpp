#include "Network/Xor32Packet.h"
#include "Protocol/Player/SpecialTime.h"

#include "Network/Delivery.h"
#include "Network/ProtocolError.h"
#include "Protocol/Outgoing.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

// Client::Protocol::Player, the time of an item (29): the GameServer's C3 06 29 after the Ale and the client's report
// of one that did not arrive encrypted. The values are made up.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Protocol::Player::ReadItemSpecialTime;
using Client::Protocol::Player::WriteClearItemSpecialTimeReport;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// 0x4d47ea..0x4d4845: the timer at pkt[3] and the time at pkt[4..5], low byte first (MOV AX, word [EDI + 4]).
TEST(SpecialTimeProtocolTest, ReadsTheTimerAndTheTimeLowByteFirst)
{
    const auto time = ReadItemSpecialTime(PacketOf(Bytes({0xc1, 0x06, 0x29, 0x02, 0x34, 0x12})));

    ASSERT_TRUE(time.HasValue());
    EXPECT_EQ(time.Value().timer, 2);
    EXPECT_EQ(time.Value().time, 0x1234);
    EXPECT_EQ(ErrorOf(ReadItemSpecialTime(PacketOf(Bytes({0xc1, 0x06, 0x2a, 0x02, 0x34, 0x12})))),
              ProtocolError::WrongPacket);
}

// 0x4d4020 reads up to pkt[5].
TEST(SpecialTimeProtocolTest, ReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(ReadItemSpecialTime, Bytes({0xc1, 0x06, 0x29, 0x00, 0x00, 0x00}));
}

// 0x4d404a..0x4d4706: C1 06 F1 03 00 29, with the XOR32 and encrypted.
TEST(SpecialTimeProtocolTest, TheClearReportIsF103WithTheOpcode)
{
    const auto report = WriteClearItemSpecialTimeReport();

    EXPECT_EQ(report.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(report.packet).Bytes(), Bytes({0xc1, 0x06, 0xf1, 0x03, 0x00, 0x29})));
}
} // namespace
