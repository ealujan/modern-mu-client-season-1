#include "Protocol/Player/PkLevel.h"

#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"

#include <gtest/gtest.h>

// A character's PK state (F3 08, S to C), 0x4d3b50: the key at pkt[4..5], high byte first, and the state at pkt[6].
namespace
{
using Client::Network::ProtocolError;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
namespace Player = Client::Protocol::Player;

TEST(PkLevelProtocolTest, ReadsTheKeyBigEndianAndTheLevel)
{
    const auto read = Player::ReadPkLevel(PacketOf(Bytes({0xc1, 0x07, 0xf3, 0x08, 0x12, 0x34, 0x05})));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().key, 0x1234);
    EXPECT_EQ(read.Value().level, 5);
}

// 0x4d3b5f..0x4d3b86 reads pkt[4], pkt[5] and pkt[6]: without the seven bytes, TooShort; another subcode, WrongPacket.
TEST(PkLevelProtocolTest, NeedsSevenBytesAndTheSubcode08)
{
    EXPECT_EQ(ErrorOf(Player::ReadPkLevel(PacketOf(Bytes({0xc1, 0x06, 0xf3, 0x08, 0x12, 0x34})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Player::ReadPkLevel(PacketOf(Bytes({0xc1, 0x07, 0xf3, 0x06, 0x12, 0x34, 0x05})))),
              ProtocolError::WrongPacket);
}

TEST(PkLevelProtocolTest, ReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(Player::ReadPkLevel, Bytes({0xc1, 0x07, 0xf3, 0x08, 0x12, 0x34, 0x05}));
}
} // namespace
